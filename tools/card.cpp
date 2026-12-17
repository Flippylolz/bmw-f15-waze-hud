// Single offline frame -> card preview. No device or service connection.
#include "f15_player.hpp"
#include "render.h"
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
}  // namespace

int main(int argc, char** argv) {
  using namespace f15;
  if (argc!=3 || isatty(STDIN_FILENO) || isatty(STDOUT_FILENO)) return usage();
  bool bgra=!std::strcmp(argv[1],"bgra"), yuv=!std::strcmp(argv[1],"i420");
  bool raw=!std::strcmp(argv[2],"pixels"), source=!std::strcmp(argv[2],"source");
  if (!(bgra || yuv) || (source && !bgra) ||
      (!source && !raw && std::strcmp(argv[2],"png"))) return usage();
  Bytes input(bgra?SourceBytes:PlanarBytes);
  if (std::fread(input.data(),1,input.size(),stdin)!=input.size() ||
      std::fgetc(stdin)!=EOF || std::ferror(stdin)) {
    std::fprintf(stderr,"Expected exactly %zu bytes from one decoded frame.\n",input.size());
    return 2;
  }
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
      int needed=-chs_f15_rle32(&picture,nullptr,0);
      if (needed<1 || needed>int(MaxPacket)) {
        std::fprintf(stderr,"Rejected card of %d bytes (limit %u).\n",needed,unsigned(MaxPacket));
        return 4;
      }
      std::fprintf(stderr,"card %d bytes\n",needed);
    } else {
      std::fprintf(stderr,"empty 0 bytes\n");
    }
    pixels.reserve(FrameBytes);
    for(unsigned i=0;i<Pixels;i++) {
      uint32_t v=s.pixels()[i];
      for(unsigned k=0;k<32;k+=8) pixels.push_back(uint8_t(v>>k));
    }
  }
  Bytes out;
  if (raw) out.swap(pixels);
  else if (!preview(pixels,source?SourceW:W,out)) return 1;
  if (std::fwrite(out.data(),1,out.size(),stdout)!=out.size() || std::fflush(stdout)) return 1;
  return 0;
}
