// macOS-only integration test. Locally generated frames stay in memory.
// VideoToolbox exercises lossy H.264. No capture, phone, file input codec
// or network receiver is involved.
#include "f15_stream.hpp"
#include "f15_carplay.hpp"
#include <cstring>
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

struct chs {};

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

void encode(Samples& out,const std::array<Bytes,5>& frames) {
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
  CFRelease(attr);
}

struct Score {
  Bytes expected;
  unsigned sent=0,ended=0,heartbeat=0,max_bytes=0,compared=0;
  double min_overlap=1.;
} score;

// Feed the real compressed bytes through CarPlay::unit. VideoToolbox uses
// length-prefixed NALs. The upstream player consumes Annex B start codes.
// The format description supplies the parameter sets to this test decoder.
const uint8_t prefix[]={0,0,0,1};
struct Codec {
  Samples* samples=nullptr;
  unsigned index=0;
  VTDecompressionSessionRef decoder=nullptr;
  int length_bytes=0;
  Bytes payload,config,y,u,v;
  H264Pic pic{};
} vt;

Bytes annex(CMSampleBufferRef sample) {
  auto format=CMSampleBufferGetFormatDescription(sample);
  CHECK(format && CMFormatDescriptionGetMediaSubType(format)==kCMVideoCodecType_H264);
  size_t parameters=0;
  STATUS(CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format,0,nullptr,nullptr,
                                                           &parameters,&vt.length_bytes));
  CHECK(vt.length_bytes>=1 && vt.length_bytes<=4 && parameters>=2);
  Bytes out;
  if (!vt.index) {
    for(size_t i=0;i<parameters;i++) {
      const uint8_t* p=nullptr;
      size_t bytes=0;
      STATUS(CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format,i,&p,&bytes,nullptr,nullptr));
      CHECK(p && bytes);
      out.insert(out.end(),prefix,prefix+4);
      out.insert(out.end(),p,p+bytes);
    }
  }
  vt.config=out;
  auto block=CMSampleBufferGetDataBuffer(sample);
  CHECK(block);
  vt.payload.resize(CMBlockBufferGetDataLength(block));
  STATUS(CMBlockBufferCopyDataBytes(block,0,vt.payload.size(),vt.payload.data()));
  for(size_t pos=0;pos<vt.payload.size();) {
    CHECK(vt.payload.size()-pos>=size_t(vt.length_bytes));
    uint32_t n=0;
    for(int k=0;k<vt.length_bytes;k++) n=n*256u+vt.payload[pos++];
    CHECK(n>0 && n<=vt.payload.size()-pos);
    out.insert(out.end(),prefix,prefix+4);
    out.insert(out.end(),vt.payload.begin()+pos,vt.payload.begin()+pos+n);
    pos+=n;
  }
  return out;
}

void* decoder_open() {
  auto format=CMSampleBufferGetFormatDescription(vt.samples->compressed[0]);
  auto attr=pixel_attributes();
  VTDecompressionOutputCallbackRecord rec{Samples::received,vt.samples};
  STATUS(VTDecompressionSessionCreate(nullptr,format,nullptr,attr,&rec,&vt.decoder));
  CFRelease(attr);
  return &vt;
}
void decoder_close(void* ctx) {
  CHECK(ctx==&vt);
  STATUS(VTDecompressionSessionFinishDelayedFrames(vt.decoder));
  STATUS(VTDecompressionSessionWaitForAsynchronousFrames(vt.decoder));
  VTDecompressionSessionInvalidate(vt.decoder);
  CFRelease(vt.decoder);
  vt.decoder=nullptr;
}

int decoder_read(void* ctx,const uint8_t* unit,unsigned bytes,H264Pic* picture) {
  CHECK(ctx==&vt && vt.index<count && picture);
  // Only test samples from annex() above. Verify the reconstituted payload
  // byte for byte before passing it to the real, synchronous decoder.
  Bytes avcc;
  const uint8_t* end=unit+bytes;
  CHECK(bytes>vt.config.size() && std::equal(vt.config.begin(),vt.config.end(),unit));
  for(auto p=unit+vt.config.size();p!=end;) {
    CHECK(end-p>=5 && !std::memcmp(p,prefix,4));
    p+=4;
    auto stop=std::search(p,end,prefix,prefix+4);
    CHECK(stop>p);
    auto length=uint32_t(stop-p);
    for(int k=vt.length_bytes-1;k>=0;k--) avcc.push_back(uint8_t(length>>(8*k)));
    avcc.insert(avcc.end(),p,stop);
    p=stop;
  }
  CHECK(!avcc.empty() && avcc==vt.payload);
  auto original=vt.samples->compressed[vt.index];
  auto format=CMSampleBufferGetFormatDescription(original);
  CMSampleTimingInfo timing{};
  STATUS(CMSampleBufferGetSampleTimingInfo(original,0,&timing));
  CMBlockBufferRef block=nullptr;
  size_t length=avcc.size();
  STATUS(CMBlockBufferCreateWithMemoryBlock(nullptr,nullptr,length,kCFAllocatorDefault,
                                            nullptr,0,length,0,&block));
  STATUS(CMBlockBufferReplaceDataBytes(avcc.data(),block,0,length));
  CMSampleBufferRef sample=nullptr;
  STATUS(CMSampleBufferCreateReady(nullptr,block,format,1,1,&timing,1,&length,&sample));
  STATUS(VTDecompressionSessionDecodeFrame(vt.decoder,sample,0,nullptr,nullptr));
  STATUS(VTDecompressionSessionWaitForAsynchronousFrames(vt.decoder));
  CFRelease(sample);
  CFRelease(block);
  auto pb=vt.samples->decoded.at(vt.index++);
  CHECK(pb);
  // Turn full-range NV12 into I420 while the two source planes are locked.
  CHECK(CVPixelBufferGetPixelFormatType(pb)==pixel_format);
  CHECK(CVPixelBufferGetWidth(pb)==SourceW && CVPixelBufferGetHeight(pb)==H);
  CHECK(CVPixelBufferGetPlaneCount(pb)==2 && CVPixelBufferGetHeightOfPlane(pb,1)==H/2);
  STATUS(CVPixelBufferLockBaseAddress(pb,kCVPixelBufferLock_ReadOnly));
  auto y=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,0));
  auto uv=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,1));
  size_t ys=CVPixelBufferGetBytesPerRowOfPlane(pb,0),pitch=CVPixelBufferGetBytesPerRowOfPlane(pb,1);
  CHECK(y && uv && ys>=SourceW && ys<=65536 && pitch>=SourceW && pitch<=65536);
  vt.y.resize(ys*H);
  vt.u.resize(SourceW*H/4);
  vt.v.resize(SourceW*H/4);
  for(unsigned row=0;row<H;row++) std::memcpy(vt.y.data()+row*ys,y+row*ys,SourceW);
  for(unsigned row=0;row<H/2;row++) for(unsigned col=0;col<SourceW/2;col++) {
    vt.u[row*(SourceW/2)+col]=uv[row*pitch+2*col];
    vt.v[row*(SourceW/2)+col]=uv[row*pitch+2*col+1];
  }
  STATUS(CVPixelBufferUnlockBaseAddress(pb,kCVPixelBufferLock_ReadOnly));
  vt.pic={vt.y.data(),vt.u.data(),vt.v.data(),SourceW,H,int(ys),SourceW/2};
  *picture=vt.pic;
  return 1;
}
PlaneBytes readable(void*,const H264Pic&) { return {vt.y.size(),vt.u.size(),vt.v.size()}; }

// The typed provider publishes the uncompressed ARGB words directly. Pass
// them through the existing simulated backend and verify HvIo produces the
// very same image on every decoded frame.
struct chs_caps available{};
struct chs_bitmap_info geometry{};
struct chs client{};
std::vector<uint32_t> received;
bool ended=false;

chs_t* start(const char* app,uint32_t abi) {
  CHECK(!std::strcmp(app,"carplay-video") && abi==CHS_ABI);
  return &client;
}
void close_client(chs_t* c) { CHECK(c==&client); }
int poll(chs_t*,chs_event*) { return 0; }
int read_caps(chs_t*,struct chs_caps* output) { *output=available; return CHS_OK; }
int probe(chs_t*,uint8_t,uint8_t,struct chs_bitmap_info* output) { *output=geometry; return CHS_OK; }
int claim(chs_t*,uint8_t display,uint8_t area,uint8_t kinds,uint32_t flags) {
  CHECK(display==CHS_DISPLAY_HUD && area==CHS_AREA_MAP && kinds==CHS_KIND_BITMAP && !flags);
  return CHS_OK;
}
int release(chs_t*,uint8_t,uint8_t) {
  CHECK(lab_withdraw());
  ++score.ended;
  received.clear();
  return CHS_OK;
}
int present(chs_t*,uint8_t display,uint8_t area,const struct chs_bitmap* b) {
  CHECK(display==CHS_DISPLAY_HUD && area==CHS_AREA_MAP && b && b->pixels);
  CHECK(b->format==CHS_PIX_ARGB8888 && b->w==W && b->h==H && !b->x && !b->y);
  const auto* words=static_cast<const uint32_t*>(b->pixels);
  received.assign(words,words+Pixels);
  observed o{};
  CHECK(lab_present(words,W,H,0,0,&o)==0);
  CHECK(o.uploads==1 && o.switched && !o.bad_geometry && !o.bad_destination && !o.bad_order);
  CHECK(o.bytes>0 && o.bytes<=MaxPacket && o.surface==21+score.sent%2);
  score.max_bytes=std::max(score.max_bytes,o.bytes);
  ++score.sent;
  return CHS_OK;
}
bool begin(void*,const SecondaryPlan& plan) {
  CHECK(plan.session==3 && plan.stream==111 && plan.layout.phone_w==SourceW && plan.layout.phone_h==H);
  CHECK(plan.mode==Request::WazeNormal && plan.destination==CHS_DISPLAY_HUD);
  return true;
}
SecondaryReceipt readback(void*,uint64_t now) {
  // Read the dimensions of the actual encoded sample and simulated HUD.
  // The host fixture supplies the synthetic session and screen metadata.
  const auto format=CMSampleBufferGetFormatDescription(vt.samples->compressed.at(vt.index));
  const auto size=CMVideoFormatDescriptionGetDimensions(format);
  CHECK(size.width>0 && size.height>0);
  const auto& output=geometry.nominal;
  return {SecondaryStatus::Confirmed,3,now,111,Feed::Secondary,Request::WazeNormal,
          SecondaryView::TopAlignedGuidance,
          {unsigned(size.width),unsigned(size.height),output.w,output.h,output.x,output.y},true,CHS_DISPLAY_HUD};
}
void stop(void*,uint64_t id) { CHECK(id==3 && !ended); ended=true; }
void unexpected_keyframe(void*,uint64_t) {
  std::fprintf(stderr,"Healthy video unexpectedly requested a new keyframe.\n");
  std::exit(1);
}
void heartbeat() { ++score.heartbeat; }
void clear_card() { CHECK(received.empty() && score.ended==1); }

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
  CHECK(words==received);
  ++score.compared;
  return 1;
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
  encode(samples,frames);
  vt.samples=&samples;
  lab_caps cap{};
  CHECK(lab_open(&cap,&available,&geometry)==0);
  auto cfg=negotiate(available,geometry,Request::WazeNormal,true);
  CHECK(cfg.state==State::Ready);
  pip::HvIo io{};
  io.picture=render;io.idle=heartbeat;io.end=clear_card;
  std::unique_ptr<PlayerStream> stream(new PlayerStream(3,io));
  const HudClient hud{start,close_client,poll,read_caps,probe,claim,release,present};
  const AnnexBDecoder codec{decoder_open,decoder_close,decoder_read,readable};
  std::unique_ptr<CarPlay> session(new CarPlay(3,Request::WazeNormal,true,hud,{nullptr,begin,stop,unexpected_keyframe,readback},&codec));
  CHECK(session->step(900,true)==Delivery::Ready);
  // Schedule the first blank exactly one keyframe interval after the last
  // card, without changing the original codec timestamps or payloads.
  constexpr uint64_t gap=CarPlay::KeyMs-1000/fps;
  for(int i=0;i<count;i++) {
    score.expected=gold[i/repeats];
    auto unit=annex(samples.compressed.at(i));
    uint64_t now=1000+uint64_t(i)*1000/fps+(i>=40 ? gap : 0);
    // Let all ten blanks spend a second in a simulated delivery queue.
    // A clear must not discard the following nine unique access units.
    const uint64_t captured=now-(i>=40 ? 1000 : 0);
    auto d=session->unit(now,true,{3,111,captured,unit.data(),unit.size()});
    CHECK(vt.index==unsigned(i+1));
    Decoded in{3,Feed::Secondary,captured,1,&vt.pic,readable(&vt,vt.pic)};
    CHECK(stream->step(cfg,&in,now)==d);
    if(i<40) CHECK(d==Delivery::Sent);
    else if(i==40) CHECK(d==Delivery::Cleared);
    else CHECK(d==Delivery::Waiting);
  }
  CHECK(stream->step(cfg,nullptr,3010+gap,true)==Delivery::Ended);
  CHECK(session->step(3010+gap,false)==Delivery::Ended && ended && !vt.decoder && vt.index==count);
  CHECK(score.sent==40 && score.compared==40 && score.ended==1 && score.heartbeat==count);
  std::puts("VideoToolbox: 50 synthetic Annex B access units decoded, both callback paths matched");
  lab_close();
  std::printf("H.264 replay: %u accepted cards, 10 blank frames, %u clear. "
              "Min bright mask IoU %.2f%%, peak %u compressed bytes.\n",
              score.sent,score.ended,100.*score.min_overlap,score.max_bytes);
  return 0;
}
