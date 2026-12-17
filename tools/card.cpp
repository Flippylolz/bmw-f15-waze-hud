// Single offline frame -> card preview. No device or service connection.
#include "f15_player.hpp"
#include "f15_recovery_file.h"
#include "render.h"
#include <csignal>
#include <cstdio>
#include <cstring>
#include <vector>
#include <unistd.h>
#include <zlib.h>

namespace {
using Bytes=std::vector<uint8_t>;

void number(Bytes& out, uint32_t n) {
  out.push_back(uint8_t(n>>24));
  out.push_back(uint8_t(n>>16));
  out.push_back(uint8_t(n>>8));
  out.push_back(uint8_t(n));
}

void chunk(Bytes& out,const char* name,const Bytes& data) {
  number(out,uint32_t(data.size()));
  size_t offset=out.size();
  out.insert(out.end(),name,name+4);
  out.insert(out.end(),data.begin(),data.end());
  number(out,uint32_t(crc32(0,out.data()+offset,uInt(data.size()+4))));
}

// An unlit pixel is shown as black. RGB only, no colour management or scaling.
bool preview(const Bytes& bgra, unsigned width, Bytes& png) {
  if (bgra.size()!=width*f15::H*4u) return false;
  png={137,80,78,71,13,10,26,10};
  Bytes hdr;
  number(hdr,width);
  number(hdr,f15::H);
  hdr.insert(hdr.end(),{8,2,0,0,0});
  chunk(png,"IHDR",hdr);
  Bytes raw;
  for(unsigned y=0;y<f15::H;y++) {
    raw.push_back(0);
    for(unsigned x=0;x<width;x++) {
      auto p=&bgra[(y*width+x)*4];
      for(int k=2;k>=0;k--) raw.push_back(p[3]<128?0:p[k]);
    }
  }
  uLongf len=compressBound(raw.size());
  Bytes compressed(len);
  if (compress2(compressed.data(),&len,raw.data(),raw.size(),9)!=Z_OK) return false;
  compressed.resize(len);
  chunk(png,"IDAT",compressed);
  chunk(png,"IEND",{});
  return true;
}

int usage() {
  std::fprintf(stderr,
    "Usage: build/card bgra|i420 png|pixels < single-frame > result\n"
    "       build/card bgra source < synthetic-frame > input.png\n"
    "Both input formats are 288 x 150. Output is a 286 x 150 card,\n"
    "or a 288 x 150 input preview in source mode. See docs/FEATURES.md.\n");
  return 2;
}
int failed(f15_incident incident, int status) {
  const int saved=f15_rescue_file(nullptr,&incident);
  std::fprintf(stderr,"Card processing failed. %s\n", saved ?
               "Saved .f15-recovery/last-incident.json" : "Recovery log unavailable.");
  return status;
}

int convert(int argc, char** argv, f15_incident& incident) {
  using namespace f15;
  if (argc!=3 || isatty(STDIN_FILENO) || isatty(STDOUT_FILENO)) return usage();
  bool bgra=!std::strcmp(argv[1],"bgra"), yuv=!std::strcmp(argv[1],"i420");
  bool raw=!std::strcmp(argv[2],"pixels"), source=!std::strcmp(argv[2],"source");
  if (!(bgra || yuv) || (source && !bgra) ||
      (!source && !raw && std::strcmp(argv[2],"png"))) return usage();
  std::signal(SIGPIPE,SIG_IGN);
  incident.stage=F15_STAGE_INPUT;
  Bytes input(bgra?SourceBytes:PlanarBytes);
  const bool complete=std::fread(input.data(),1,input.size(),stdin)==input.size() &&
                      std::fgetc(stdin)==EOF;
  if (std::ferror(stdin)) return failed(incident,2);
  if (!complete) {
    std::fprintf(stderr,"Expected exactly %zu bytes from one decoded frame.\n",input.size());
    return 2;
  }
  incident.stage=F15_STAGE_RENDER;
  Bytes pixels;
  if (source) {
    pixels.swap(input);
  } else {
    static Session s;
    Target target{"bmw-f15-6wa",true,true,true,true,0,0,W,H};
    Frame frame{input.data(),input.size(),bgra?Row:SourceW,SourceW,H,1,
                bgra?Format::BGRA:Format::I420};
    auto result=s.frame(target,frame,1);
    if (result.action==Outcome::Present) {
      struct chs_picture picture{};
      picture.argb=s.pixels();
      picture.w=W;
      picture.h=H;
      // Size-only pass. No encoded bytes are exported.
      incident.stage=F15_STAGE_ENCODE;
      const auto needed=-static_cast<long long>(chs_f15_rle32(&picture,nullptr,0));
      if (needed<1) return failed(incident,4);
      if (needed>int(MaxPacket)) {
        std::fprintf(stderr,"Rejected card of %lld bytes (limit %u).\n",needed,unsigned(MaxPacket));
        return 4;
      }
      std::fprintf(stderr,"card %lld bytes\n",needed);
    } else {
      std::fprintf(stderr,"empty 0 bytes\n");
    }
    pixels.reserve(FrameBytes);
    for(unsigned i=0;i<Pixels;i++) {
      uint32_t v=s.pixels()[i];
      for(unsigned k=0;k<32;k+=8) pixels.push_back(uint8_t(v>>k));
    }
  }
  incident.stage=F15_STAGE_ENCODE;
  Bytes out;
  if (raw) out.swap(pixels);
  else if (!preview(pixels,source?SourceW:W,out)) return failed(incident,1);
  incident.stage=F15_STAGE_OUTPUT;
  if (std::fwrite(out.data(),1,out.size(),stdout)!=out.size() || std::fflush(stdout))
    return failed(incident,1);
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  f15_incident incident{F15_INCIDENT_ABI,F15_AREA_CARD,F15_STAGE_SETUP,F15_REASON_FAILURE,0};
  try {
    return convert(argc,argv,incident);
  } catch (...) {
    incident.reason=F15_REASON_EXCEPTION;
    return failed(incident,1);
  }
}
