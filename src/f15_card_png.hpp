// PNG previews shared by the two desktop card tools. All geometry is fixed
// by the caller. The file carries no source metadata.
#ifndef F15_CARD_PNG_HPP
#define F15_CARD_PNG_HPP

#include <stdint.h>
#include <vector>
#include <zlib.h>

namespace f15png {
using Bytes=std::vector<uint8_t>;

inline void number(Bytes& out, uint32_t n) {
  out.push_back(uint8_t(n>>24));
  out.push_back(uint8_t(n>>16));
  out.push_back(uint8_t(n>>8));
  out.push_back(uint8_t(n));
}

inline void chunk(Bytes& out,const char* name,const Bytes& data) {
  number(out,uint32_t(data.size()));
  size_t offset=out.size();
  out.insert(out.end(),name,name+4);
  out.insert(out.end(),data.begin(),data.end());
  number(out,uint32_t(crc32(0,out.data()+offset,uInt(data.size()+4))));
}

// An unlit pixel is shown as black. RGB only, no colour management or scaling.
inline bool preview(const Bytes& bgra, unsigned width, unsigned height, Bytes& png) {
  if (bgra.size()!=size_t(width)*height*4u) return false;
  png={137,80,78,71,13,10,26,10};
  Bytes hdr;
  number(hdr,width);
  number(hdr,height);
  hdr.insert(hdr.end(),{8,2,0,0,0});
  chunk(png,"IHDR",hdr);
  Bytes raw;
  for(unsigned y=0;y<height;y++) {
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

}  // namespace f15png
#endif
