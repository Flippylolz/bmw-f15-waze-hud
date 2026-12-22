// A deliberately narrow low-delay Annex B profile for the desktop receiver.
// No phone negotiation, packet transport or persistent frame storage.
#include "f15_mac_decoder.h"
#if !defined(__APPLE__) || !defined(CHS_HOST) || !defined(CHS_F15_LAB) || defined(__QNXNTO__)
#error This decoder requires the isolated macOS bench.
#endif
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoToolbox/VideoToolbox.h>
#include <cstring>
#include <new>

namespace {
constexpr unsigned W=288, H=150, MaxBytes=1u<<20, MaxNals=192, Invalid=~0u;
constexpr auto NV12=kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;

// The H.264 fields checked here fit in the first 24 RBSP bytes. Leave
// entropy decoding and validation of the remaining syntax to VideoToolbox.
class Header {
  uint8_t bytes[24]{};
  unsigned pos=0, end=0;
 public:
  Header(const uint8_t* nal,unsigned n) {
    for(unsigned i=1;i<n && end<sizeof(bytes)*8;i++) {
      if(i>=3 && !nal[i-2] && !nal[i-1] && nal[i]==3) continue;
      bytes[end/8]=nal[i];
      end+=8;
    }
  }
  unsigned bits(unsigned n) {
    if(n>end-pos) return Invalid;
    unsigned v=0;
    for(unsigned i=0;i<n;++i,++pos) v=(v<<1)|((bytes[pos/8]>>(7-pos%8))&1u);
    return v;
  }
  unsigned ue() {
    unsigned zeros=0, b;
    while(!(b=bits(1))) if(++zeros>15) return Invalid;
    auto low=bits(zeros);
    return b==1 && low!=Invalid ? (1u<<zeros)-1+low : Invalid;
  }
};

struct Format {
  unsigned sps=0, pps=0, frame_bits=0, order_bits=0, frame=0, order=0, step=0;
  bool offset=false;
  bool sequence(Header r) {
    auto profile=r.bits(8);
    r.bits(16); // constraint flags, level
    sps=r.ue();
    if(sps>31) return false;
    if(profile==100) {
      // High profile, 4:2:0 and 8 bits per component. No scaling lists.
      if(r.ue()!=1 || r.ue() || r.ue() || r.bits(2)) return false;
    } else if(profile!=66 && profile!=77) return false;
    auto width=r.ue(), type=r.ue();
    if(width>12) return false;
    frame_bits=width+4;
    order_bits=0;
    if(!type) {
      auto length=r.ue();
      if(length>12) return false;
      order_bits=length+4;
    } else if(type!=2) return false;
    // At most 16 references, no gaps, progressive 18x10 macroblocks.
    // The only crop allowed is five pairs of rows off the bottom.
    if(r.ue()>16 || r.bits(1) || r.ue()!=17 || r.ue()!=9 || r.bits(1)!=1) return false;
    r.bits(1);
    return r.bits(1)==1 && !r.ue() && !r.ue() && !r.ue() && r.ue()==5;
  }
  bool picture(Header r) {
    pps=r.ue();
    if(pps>255 || r.ue()!=sps) return false;
    r.bits(1); // entropy coding mode
    offset=r.bits(1)!=0;
    return !r.ue(); // no slice groups
  }
};

unsigned prefix(const uint8_t* p,unsigned n) {
  if(n<3 || p[0] || p[1]) return 0;
  if(p[2]==1) return 3;
  return n>=4 && !p[2] && p[3]==1 ? 4 : 0;
}

// A four-byte AVCC length replaces each 3- or 4-byte prefix. At most
// MaxNals extra bytes are needed. Do not retain parameter-set pointers.
struct Unit {
  const uint8_t* sets[2]{};
  size_t lengths[2]{};
  unsigned used=0, mb=0, id=0;
  bool key=false;
  bool slice(Header r,Format& fmt,bool sync) {
    if(!fmt.frame_bits || (sets[0] && !sets[1])) return false;
    unsigned first=r.ue(), type=r.ue();
    if(first>=180 || (used ? first<=mb : first!=0)) return false;
    if(used && sync!=key) return false;
    if(sync ? type!=2 && type!=7 : type!=0 && type!=5) return false;
    if(r.ue()!=fmt.pps || r.bits(fmt.frame_bits)!=(sync?0:fmt.frame)) return false;
    if(sync) {
      auto index=r.ue();
      if(index>65535 || (used && id!=index)) return false;
      id=index;
    }
    // Apple's hardware and software encoders can advance picture order
    // by one and two respectively. Lock that cadence after the first P.
    unsigned poc=r.bits(fmt.order_bits);
    if(fmt.order_bits && fmt.offset && r.ue()!=0) return false;
    if(!sync && fmt.order_bits && !fmt.step) {
      if(poc!=1 && poc!=2) return false;
      fmt.step=poc;
    }
    if(poc!=(sync?0:(fmt.order+fmt.step)&((1u<<fmt.order_bits)-1))) return false;
    mb=first;
    key=sync;
    return true;
  }
  bool parse(Format& fmt,const uint8_t* p,unsigned n,uint8_t* avcc) {
    unsigned lead=prefix(p,n), count=0;
    while(lead) {
      p+=lead;
      n-=lead;
      unsigned next=0;
      while(next<n && !(lead=prefix(p+next,n-next))) ++next;
      unsigned length=next;
      while(length && !p[length-1]) --length;
      if(++count>MaxNals || length<2 || (p[0]&128)) return false;
      unsigned kind=p[0]&31;
      if(kind==9 && count!=1) return false;
      if(kind==6 || kind==9) {
        if(used || (p[0]&96)) return false; // skip leading SEI and AUD
      } else {
        if(!(p[0]&96)) return false; // every picture must be a reference
        if(kind==7 || kind==8) {
          auto i=kind-7;
          if(used || sets[i] || length>1024) return false;
          Header h(p,length);
          if(i ? !sets[0] || !fmt.picture(h) : !fmt.sequence(h)) return false;
          sets[i]=p;
          lengths[i]=length;
        } else {
          if(kind!=1 && kind!=5) return false;
          if(!slice(Header(p,length),fmt,kind==5)) return false;
          for(int shift=24;shift>=0;shift-=8) avcc[used++]=uint8_t(length>>shift);
          std::memcpy(avcc+used,p,length);
          used+=length;
        }
      }
      p+=next;
      n-=next;
    }
    if(!used || (sets[0] && !key)) return false;
    fmt.frame=((key?0:fmt.frame)+1)&((1u<<fmt.frame_bits)-1);
    if(key) fmt.step=fmt.order=0;
    else fmt.order=(fmt.order+fmt.step)&((1u<<fmt.order_bits)-1);
    return true;
  }
};

bool copy_nv12(CVPixelBufferRef pb,uint8_t* y,uint8_t* u,uint8_t* v) {
  if(CVPixelBufferGetPixelFormatType(pb)!=NV12 || CVPixelBufferGetPlaneCount(pb)!=2 ||
     CVPixelBufferGetWidth(pb)!=W || CVPixelBufferGetHeight(pb)!=H ||
     CVPixelBufferGetWidthOfPlane(pb,0)!=W || CVPixelBufferGetHeightOfPlane(pb,0)!=H ||
     CVPixelBufferGetWidthOfPlane(pb,1)!=W/2 || CVPixelBufferGetHeightOfPlane(pb,1)!=H/2) return false;
  auto matrix=CVBufferCopyAttachment(pb,kCVImageBufferYCbCrMatrixKey,nullptr);
  if(!matrix) return false;
  bool ok=CFEqual(matrix,kCVImageBufferYCbCrMatrix_ITU_R_601_4);
  CFRelease(matrix);
  constexpr auto flag=kCVPixelBufferLock_ReadOnly;
  if(!ok || CVPixelBufferLockBaseAddress(pb,flag)) return false;
  auto yy=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,0));
  auto uv=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,1));
  size_t ys=CVPixelBufferGetBytesPerRowOfPlane(pb,0), pitch=CVPixelBufferGetBytesPerRowOfPlane(pb,1);
  ok=yy && uv && ys>=W && ys<=65536 && pitch>=W && pitch<=65536;
  if(ok) {
    for(unsigned r=0;r<H;r++) std::memcpy(y+r*W,yy+r*ys,W);
    for(unsigned r=0;r<H/2;r++) for(unsigned c=0;c<W/2;c++) {
      u[r*(W/2)+c]=uv[r*pitch+2*c];
      v[r*(W/2)+c]=uv[r*pitch+2*c+1];
    }
  }
  return CVPixelBufferUnlockBaseAddress(pb,flag)==noErr && ok;
}

class Decoder {
  Format fmt;
  CMVideoFormatDescriptionRef description=nullptr;
  VTDecompressionSessionRef session=nullptr;
  uint8_t avcc[MaxBytes+MaxNals], y[W*H], u[W*H/4], v[W*H/4];
  CMTime expected{};
  uint32_t sequence=0, callbacks=0;
  bool valid=false;

  void release() {
    if(session) {
      VTDecompressionSessionInvalidate(session);
      CFRelease(session);
      session=nullptr;
    }
    if(description) {
      CFRelease(description);
      description=nullptr;
    }
  }
  bool configure(Unit& au) {
    release();
    if(CMVideoFormatDescriptionCreateFromH264ParameterSets(nullptr,2,au.sets,au.lengths,4,&description)) return false;
    auto size=CMVideoFormatDescriptionGetDimensions(description);
    auto range=CMFormatDescriptionGetExtension(description,kCMFormatDescriptionExtension_FullRangeVideo);
    auto matrix=CMFormatDescriptionGetExtension(description,kCMFormatDescriptionExtension_YCbCrMatrix);
    if(size.width!=W || size.height!=H || range!=kCFBooleanTrue || !matrix ||
       !CFEqual(matrix,kCVImageBufferYCbCrMatrix_ITU_R_601_4)) return false;
    int pixel=int(NV12);
    auto number=CFNumberCreate(nullptr,kCFNumberIntType,&pixel);
    if(!number) return false;
    auto attrs=CFDictionaryCreateMutable(nullptr,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(attrs) {
      CFDictionarySetValue(attrs,kCVPixelBufferPixelFormatTypeKey,number);
      VTDecompressionOutputCallbackRecord rec{receive,this};
      if(VTDecompressionSessionCreate(nullptr,description,nullptr,attrs,&rec,&session)) release();
      CFRelease(attrs);
    }
    CFRelease(number);
    return session;
  }
  static void receive(void* ctx,void* tag,OSStatus status,VTDecodeInfoFlags flags,
                      CVImageBufferRef pb,CMTime time,CMTime) {
    auto& d=*static_cast<Decoder*>(ctx);
    d.valid=++d.callbacks==1 && tag==ctx && !status && !(flags&~kVTDecodeInfo_ImageBufferModifiable) &&
            pb && CMTimeCompare(time,d.expected)==0 && copy_nv12(pb,d.y,d.u,d.v);
  }
  bool submit(size_t n) {
    CMBlockBufferRef block=nullptr;
    if(CMBlockBufferCreateWithMemoryBlock(nullptr,nullptr,n,kCFAllocatorDefault,nullptr,0,n,0,&block)) return false;
    CMSampleBufferRef sample=nullptr;
    expected=CMTimeMake(++sequence,1);
    CMSampleTimingInfo timing{kCMTimeInvalid,expected,expected};
    bool ready=!CMBlockBufferReplaceDataBytes(avcc,block,0,n) &&
        !CMSampleBufferCreateReady(nullptr,block,description,1,1,&timing,1,&n,&sample);
    CFRelease(block);
    if(!ready) return false;
    callbacks=0;
    valid=false;
    // No asynchronous or temporal processing. A successful call must
    // deliver one matching callback before DecodeFrame returns.
    VTDecodeInfoFlags flags=0;
    auto status=VTDecompressionSessionDecodeFrame(session,sample,0,this,&flags);
    CFRelease(sample);
    return !status && !(flags&~kVTDecodeInfo_ImageBufferModifiable) && valid;
  }
 public:
  ~Decoder() { release(); }
  static void* open(void*) { return new(std::nothrow) Decoder; }
  static void close(void* ctx) { delete static_cast<Decoder*>(ctx); }
  static int decode(void* ctx,const uint8_t* bytes,unsigned n,f15_cp_picture* out) {
    if(!ctx) return -1;
    auto& d=*static_cast<Decoder*>(ctx);
    Unit au;
    if(!out || !bytes || n>MaxBytes || !au.parse(d.fmt,bytes,n,d.avcc) ||
       (au.sets[0] && !d.configure(au)) || !d.submit(au.used)) {
      d.release();
      d.fmt={};
      return -1;
    }
    *out={d.y,d.u,d.v,W,H,W,W/2,sizeof(d.y),sizeof(d.u),sizeof(d.v)};
    return 1;
  }
};
} // namespace

extern "C" int f15_mac_pack_nv12(CVPixelBufferRef pb,f15_mac_i420* dst) {
  constexpr size_t Y=W*H, UV=Y/4;
  static_assert(sizeof(dst->bytes)==Y+2*UV,"I420 frame size");
  if(!dst) return 0;
  auto y=dst->bytes;
  if(pb && copy_nv12(pb,y,y+Y,y+Y+UV)) return 1;
  // An unlock failure can occur after the last pixel has been copied.
  std::memset(y,0,sizeof(dst->bytes));
  return 0;
}

extern "C" f15_cp_decoder f15_mac_decoder(void) {
  return {Decoder::open,Decoder::close,Decoder::decode};
}
