// macOS unit tests. Give the real converter failing stdio streams and
// substitute only the dependencies that cannot fail on the small fixtures.
// None of these test doubles is linked into the standalone converter.
#include "f15_stream.hpp"
#include "f15_recovery_file.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>
#include <vector>
#include <zlib.h>

namespace {
int terminal = -1;
int fake_isatty(int fd) { return terminal == fd; }
bool compress_error = false, throw_compress = false;
int fake_compress(Bytef* dst,uLongf* len,const Bytef* src,uLong size,int level) {
  if (throw_compress) throw 42;
  return compress_error ? Z_MEM_ERROR : compress2(dst,len,src,size,level);
}
unsigned saves;
bool unavailable;
f15_incident saved;
int capture(void* context, const f15_incident* event) {
  assert(!context && event && event->version==F15_INCIDENT_ABI && event->area==F15_AREA_CARD);
  ++saves;
  saved=*event;
  return unavailable ? 0 : 1;
}
FILE *input_file, *output_file;
int fail_write(void*,const char*,int) { errno=ENOSPC; return -1; }

struct Input {
  std::vector<uint8_t> data;
  size_t position;
  bool bad_eof;
};
int read_chunk(void* file,char* dst,int size) {
  auto& input=*static_cast<Input*>(file);
  if (input.position==input.data.size() && input.bad_eof) {
    errno=EIO;
    return -1;
  }
  size_t n=std::min(input.data.size()-input.position,size_t(size));
  std::memcpy(dst,input.data.data()+input.position,n);
  input.position+=n;
  return int(n);
}
unsigned sizes;
}  // namespace

extern "C" int chs_f15_rle32(const struct chs_picture* p,uint8_t* out,uint32_t cap) {
  assert(p && p->argb && !out && !cap);
  ++sizes;
  return 0;  // failed size query
}

#undef stdin
#undef stdout
#define stdin input_file
#define stdout output_file
#define isatty fake_isatty
#define compress2 fake_compress
#define f15_rescue_file capture
#define main card_main
#include "../tools/card.cpp"
#undef main
#undef f15_rescue_file
#undef compress2
#undef isatty
#undef stdout
#undef stdin

int main(int argc,char** argv) {
  using namespace f15;
  assert(argc==2);
  Input in{Bytes(SourceBytes),0,false};
  auto file=std::fopen(argv[1],"rb");
  assert(file && std::fread(in.data.data(),1,SourceBytes,file)==SourceBytes);
  assert(!std::fclose(file));
  char name[]="card", format[]="bgra", source[]="source", png[]="png";
  char* args[]={name,format,source,nullptr};
  assert(card_main(1,args)==2);
  for (int fd : {STDIN_FILENO,STDOUT_FILENO}) {
    terminal=fd;
    assert(card_main(3,args)==2);
  }
  terminal=-1;
  assert(!saves);
  Bytes invalid;
  assert(!f15png::preview(invalid,W,H,invalid));
  auto convert=[&](bool buffered) {
    in.position=0;
    input_file=funopen(&in,read_chunk,nullptr,nullptr,nullptr);
    output_file=funopen(nullptr,nullptr,fail_write,nullptr,nullptr);
    std::vector<char> buf(SourceBytes);
    assert(input_file && output_file);
    assert(!setvbuf(output_file,buf.data(),buffered?_IOFBF:_IONBF,buf.size()));
    saves=0;
    int status=card_main(3,args);
    assert(saves==1 && saved.tick_ms==0);
    assert(saved.reason==unsigned(throw_compress ? F15_REASON_EXCEPTION : F15_REASON_FAILURE));
    std::fclose(input_file);
    std::fclose(output_file);
    return status;
  };
  in.bad_eof=true;
  assert(convert(false)==2 && saved.stage==F15_STAGE_INPUT);
  in.bad_eof=false;
  compress_error=true;
  assert(convert(false)==1 && saved.stage==F15_STAGE_ENCODE);
  compress_error=false;
  throw_compress=true;
  unavailable=true;
  assert(convert(false)==1 && saved.stage==F15_STAGE_ENCODE);
  throw_compress=false;
  unavailable=false;
  assert(convert(false)==1 && saved.stage==F15_STAGE_OUTPUT); // direct write fails
  assert(convert(true)==1 && saved.stage==F15_STAGE_OUTPUT);  // buffered write succeeds, flush fails
  args[2]=png;
  assert(convert(false)==4 && sizes==1 && saved.stage==F15_STAGE_ENCODE);

  // The same encoder failure at the player boundary must never reach picture().
  pip::HvIo io{};
  io.idle=[] {};
  io.end=[] { assert(false); };
  io.picture=[](const uint8_t*,unsigned,unsigned,int,int)->int {assert(false); return -1;};
  Selection cfg{State::Ready,{"bmw-f15-6wa",true,true,true,true,0,0,W,H},{}};
  Bytes y(SourceW*H),grey(SourceW*H/4,128);
  for (unsigned i=0;i<y.size();++i) y[i]=in.data[4*i+1];
  H264Pic pic{y.data(),grey.data(),grey.data(),SourceW,H,SourceW,SourceW/2};
  Decoded sample{3,Feed::Secondary,50,1,&pic,{y.size(),grey.size(),grey.size()}};
  std::unique_ptr<PlayerStream> stream(new PlayerStream(3,io));
  assert(stream->step(cfg,&sample,50)==Delivery::Rejected && sizes==2);
  assert(!stream->showing() && !stream->pending());
  const auto unknown=negotiate({}, {}, Request::WazeNormal, true);
  assert(stream->step(unknown,&sample,51)==Delivery::Yielded && sizes==2);
  std::puts("Rejected bad I/O, terminal streams, malformed PNG input and encoder failures.");
}
