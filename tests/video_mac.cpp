// macOS-only integration test. Locally generated frames stay in memory.
// VideoToolbox exercises lossy H.264. No capture, phone, file input codec
// or network receiver is involved.
#include "f15_stream.hpp"
#include "bench.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoToolbox/VideoToolbox.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {
using namespace f15;
using Bytes=std::vector<uint8_t>;
constexpr int count=50, fps=25, repeats=10;
constexpr auto pixel_format=kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;
#define CHECK(v) do { if(!(v)) { std::fprintf(stderr,"video_mac.cpp:%d failed: %s\n",__LINE__,#v); std::exit(1); } } while(0)
#define STATUS(call) do { OSStatus e=(call); if(e) { std::fprintf(stderr,"video_mac.cpp:%d status %d: %s\n",__LINE__,int(e),#call); std::exit(1); } } while(0)

Bytes load(const std::string& path,size_t size) {
  FILE* f=std::fopen(path.c_str(),"rb");
  CHECK(f);
  Bytes b(size);
  CHECK(std::fread(b.data(),1,b.size(),f)==b.size());
  CHECK(std::fgetc(f)==EOF && !std::ferror(f));
  CHECK(std::fclose(f)==0);
  return b;
}

CFMutableDictionaryRef pixel_attributes() {
  CFMutableDictionaryRef attr=CFDictionaryCreateMutable(nullptr,1,&kCFTypeDictionaryKeyCallBacks,
                                                       &kCFTypeDictionaryValueCallBacks);
  CHECK(attr);
  int fmt=int(pixel_format);
  CFNumberRef n=CFNumberCreate(nullptr,kCFNumberIntType,&fmt);
  CHECK(n);
  CFDictionarySetValue(attr,kCVPixelBufferPixelFormatTypeKey,n);
  CFRelease(n);
  return attr;
}

struct Samples {
  std::mutex lock;
  std::array<CMSampleBufferRef,count> compressed{};
  std::array<CVPixelBufferRef,count> decoded{};
  static size_t index(CMTime t) {
    CHECK(CMTIME_IS_NUMERIC(t));
    auto pts=CMTimeConvertScale(t,fps,kCMTimeRoundingMethod_Default).value;
    CHECK(pts>=0 && pts<count);
    return size_t(pts);
  }
  static void encoded(void* ptr,void*,OSStatus status,VTEncodeInfoFlags flags,CMSampleBufferRef b) {
    auto& out=*static_cast<Samples*>(ptr);
    std::lock_guard<std::mutex> g(out.lock);
    CHECK(status==noErr && b && !(flags&kVTEncodeInfo_FrameDropped));
    auto& sample=out.compressed[index(CMSampleBufferGetPresentationTimeStamp(b))];
    CHECK(!sample && CMSampleBufferDataIsReady(b) && CMSampleBufferGetTotalSampleSize(b)>0);
    CFRetain(b);
    sample=b;
  }
  static void received(void* ptr,void*,OSStatus status,VTDecodeInfoFlags flags,
                       CVImageBufferRef b,CMTime time,CMTime) {
    auto& out=*static_cast<Samples*>(ptr);
    std::lock_guard<std::mutex> g(out.lock);
    CHECK(status==noErr && b && !(flags&kVTDecodeInfo_FrameDropped));
    auto& sample=out.decoded[index(time)];
    CHECK(!sample);
    CFRetain(b);
    sample=b;
  }
  ~Samples(){
    for(auto b:compressed) if(b) CFRelease(b);
    for(auto b:decoded) if(b) CFRelease(b);
  }
};

uint8_t clipped(double v) {
  return uint8_t(std::max(0.,std::min(255.,v+0.5)));
}
void provide_source(CVPixelBufferRef pb,const Bytes& data,unsigned seq) {
  STATUS(CVPixelBufferLockBaseAddress(pb,0));
  CHECK(CVPixelBufferGetPlaneCount(pb)==2);
  auto* yy=static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,0));
  auto* uv=static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,1));
  size_t ys=CVPixelBufferGetBytesPerRowOfPlane(pb,0), uvs=CVPixelBufferGetBytesPerRowOfPlane(pb,1);
  CHECK(yy && uv && ys>=SourceW && uvs>=SourceW);
  for(unsigned y=0;y<H;y+=2) for(unsigned x=0;x<SourceW;x+=2) {
    double u=0,v=0;
    for(unsigned dy=0;dy<2;dy++) for(unsigned dx=0;dx<2;dx++) {
      auto p=&data[4*((y+dy)*SourceW+x+dx)];
      double b=p[0],g=p[1],r=p[2];
      // Move a synthetic marker on the map. Any leak below the bar fails.
      unsigned start=20+(seq*5)%235;
      if(y>=110 && y<=120 && x>=start && x<start+10) b=255,g=204,r=36;
      yy[(y+dy)*ys+x+dx]=clipped(.299*r+.587*g+.114*b);
      u+=-.168736*r-.331264*g+.5*b;
      v+=.5*r-.418688*g-.081312*b;
    }
    uv[(y/2)*uvs+x]=clipped(128+u*.25);
    uv[(y/2)*uvs+x+1]=clipped(128+v*.25);
  }
  STATUS(CVPixelBufferUnlockBaseAddress(pb,0));
  CVBufferSetAttachment(pb,kCVImageBufferYCbCrMatrixKey,kCVImageBufferYCbCrMatrix_ITU_R_601_4,
                        kCVAttachmentMode_ShouldPropagate);
}
void set_number(VTCompressionSessionRef encoder,CFStringRef key,int value) {
  auto n=CFNumberCreate(nullptr,kCFNumberIntType,&value);
  CHECK(n);
  STATUS(VTSessionSetProperty(encoder,key,n));
  CFRelease(n);
}

void roundtrip(Samples& out,const std::array<Bytes,5>& frames) {
  auto attr=pixel_attributes();
  VTCompressionSessionRef encoder=nullptr;
  STATUS(VTCompressionSessionCreate(nullptr,SourceW,H,kCMVideoCodecType_H264,nullptr,attr,nullptr,
                                    Samples::encoded,&out,&encoder));
  STATUS(VTSessionSetProperty(encoder,kVTCompressionPropertyKey_AllowFrameReordering,kCFBooleanFalse));
  STATUS(VTSessionSetProperty(encoder,kVTCompressionPropertyKey_RealTime,kCFBooleanTrue));
  set_number(encoder,kVTCompressionPropertyKey_ExpectedFrameRate,fps);
  set_number(encoder,kVTCompressionPropertyKey_AverageBitRate,640000);
  set_number(encoder,kVTCompressionPropertyKey_MaxKeyFrameInterval,fps);
  STATUS(VTCompressionSessionPrepareToEncodeFrames(encoder));
  for(int i=0;i<count;i++) {
    CVPixelBufferRef image=nullptr;
    STATUS(CVPixelBufferCreate(nullptr,SourceW,H,pixel_format,nullptr,&image));
    provide_source(image,frames.at(i/repeats),unsigned(i));
    STATUS(VTCompressionSessionEncodeFrame(encoder,image,CMTimeMake(i,fps),CMTimeMake(1,fps),
                                           nullptr,nullptr,nullptr));
    CFRelease(image);
  }
  STATUS(VTCompressionSessionCompleteFrames(encoder,kCMTimeInvalid));
  VTCompressionSessionInvalidate(encoder);
  CFRelease(encoder);
  for(auto b:out.compressed) CHECK(b);
  auto format=CMSampleBufferGetFormatDescription(out.compressed[0]);
  CHECK(format && CMFormatDescriptionGetMediaSubType(format)==kCMVideoCodecType_H264);
  VTDecompressionSessionRef decoder=nullptr;
  VTDecompressionOutputCallbackRecord rec{Samples::received,&out};
  STATUS(VTDecompressionSessionCreate(nullptr,format,nullptr,attr,&rec,&decoder));
  CFRelease(attr);
  for(auto b:out.compressed)
    STATUS(VTDecompressionSessionDecodeFrame(decoder,b,0,nullptr,nullptr));
  STATUS(VTDecompressionSessionFinishDelayedFrames(decoder));
  STATUS(VTDecompressionSessionWaitForAsynchronousFrames(decoder));
  VTDecompressionSessionInvalidate(decoder);
  CFRelease(decoder);
  for(auto b:out.decoded) CHECK(b);
}

struct Score {
  Bytes expected;
  unsigned sent=0,ended=0,heartbeat=0,max_bytes=0;
  double min_overlap=1.;
} score;

void heartbeat(){ ++score.heartbeat; }
void clear_card(){ CHECK(lab_withdraw()); ++score.ended; }
int render(const unsigned char* pixels,unsigned width,unsigned height,int x,int y) {
  CHECK(pixels && width==W && height==H && !x && !y);
  CHECK(score.expected.size()==FrameBytes);
  unsigned intersection=0,united=0;
  std::vector<uint32_t> words(Pixels);
  for(unsigned i=0;i<Pixels;i++) {
    const auto* p=&pixels[i*4];
    const auto* reference=&score.expected[i*4];
    const bool a=p[1]>=128, b=reference[1]>=128;
    intersection+=a&&b;
    united+=a||b;
    words[i]=uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
    if(i>=W*66) CHECK(!words[i]);
  }
  CHECK(united>0);
  double overlap=double(intersection)/united;
  score.min_overlap=std::min(score.min_overlap,overlap);
  CHECK(overlap>=.94);
  observed o{};
  CHECK(lab_present(words.data(),W,H,0,0,&o)==0);
  CHECK(o.uploads==1 && o.switched && !o.bad_geometry && !o.bad_destination && !o.bad_order);
  CHECK(o.bytes>0 && o.bytes<=MaxPacket && o.surface==21+score.sent%2);
  score.max_bytes=std::max(score.max_bytes,o.bytes);
  ++score.sent;
  return 1;
}

// Convert full-range NV12 from VideoToolbox to the separate I420 planes
// expected at the CarPlay software decoder output. Preserve chroma indexing.
Delivery consume(PlayerStream& stream,const Selection& cfg,CVPixelBufferRef pb,uint64_t time) {
  CHECK(CVPixelBufferGetPixelFormatType(pb)==pixel_format);
  CHECK(CVPixelBufferGetWidth(pb)==SourceW && CVPixelBufferGetHeight(pb)==H);
  CHECK(CVPixelBufferGetPlaneCount(pb)==2 && CVPixelBufferGetHeightOfPlane(pb,1)==H/2);
  STATUS(CVPixelBufferLockBaseAddress(pb,kCVPixelBufferLock_ReadOnly));
  auto y=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,0));
  auto uv=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,1));
  size_t ys=CVPixelBufferGetBytesPerRowOfPlane(pb,0),pitch=CVPixelBufferGetBytesPerRowOfPlane(pb,1);
  CHECK(y && uv && ys>=SourceW && ys<=65536 && pitch>=SourceW && pitch<=65536);
  Bytes u(SourceW*H/4),v(SourceW*H/4);
  for(unsigned row=0;row<H/2;row++) for(unsigned col=0;col<SourceW/2;col++) {
    u[row*(SourceW/2)+col]=uv[row*pitch+2*col];
    v[row*(SourceW/2)+col]=uv[row*pitch+2*col+1];
  }
  H264Pic pic{y,u.data(),v.data(),SourceW,H,int(ys),SourceW/2};
  Decoded sample{3,Feed::Secondary,time,1,&pic,{ys*H,u.size(),v.size()}};
  auto delivery=stream.step(cfg,&sample,time);
  STATUS(CVPixelBufferUnlockBaseAddress(pb,kCVPixelBufferLock_ReadOnly));
  return delivery;
}
}  // namespace

int main(int argc,char** argv) {
  CHECK(argc==3);
  const char* names[]={"approach","near","turn","next","empty"};
  std::array<Bytes,5> frames,gold;
  for(unsigned i=0;i<5;i++){
    std::string name=std::string("/")+names[i]+".bgra";
    frames[i]=load(argv[1]+name,SourceBytes);
    gold[i]=load(argv[2]+name,FrameBytes);
  }
  Samples samples;
  roundtrip(samples,frames);
  std::puts("VideoToolbox: 50 synthetic frames encoded and decoded as H.264");
  lab_caps cap{};
  struct chs_caps caps{};
  struct chs_bitmap_info bi{};
  CHECK(lab_open(&cap,&caps,&bi)==0);
  auto cfg=negotiate(caps,bi,Request::WazeNormal,true);
  CHECK(cfg.state==State::Ready);
  pip::HvIo io{};
  io.picture=render;io.idle=heartbeat;io.end=clear_card;
  std::unique_ptr<PlayerStream> stream(new PlayerStream(3,io));
  for(int i=0;i<count;i++) {
    score.expected=gold[i/repeats];
    auto d=consume(*stream,cfg,samples.decoded.at(i),1000+uint64_t(i)*1000/fps);
    if(i<40) CHECK(d==Delivery::Sent);
    else if(i==40) CHECK(d==Delivery::Cleared);
    else CHECK(d==Delivery::Waiting);
  }
  CHECK(stream->step(cfg,nullptr,3010,true)==Delivery::Ended);
  CHECK(score.sent==40 && score.ended==1 && score.heartbeat==count);
  lab_close();
  std::printf("H.264 replay: %u accepted cards, 10 blank frames, %u clear. "
              "Min bright mask IoU %.2f%%, peak %u compressed bytes.\n",
              score.sent,score.ended,100.*score.min_overlap,score.max_bytes);
  return 0;
}
