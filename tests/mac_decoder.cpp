// Exercise the same macOS decoder as the live bench. All media is synthetic.
#include "f15_mac_decoder.h"
#include <VideoToolbox/VideoToolbox.h>
#include <CoreVideo/CoreVideo.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <utility>
#include <vector>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr,"mac_decoder.cpp:%d failed: %s\n",__LINE__,#test); std::exit(1); } } while(0)
#define OK(call) CHECK((call)==noErr)

namespace {
using Bytes=std::vector<uint8_t>;
constexpr int width=288, height=150, rate=25;
constexpr auto pixel=kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;
struct Samples {
  std::mutex lock;
  std::array<CMSampleBufferRef,4> sample{};
  static void store(void* ctx,void*,OSStatus status,VTEncodeInfoFlags flags,CMSampleBufferRef data) {
    auto& out=*static_cast<Samples*>(ctx);
    std::lock_guard<std::mutex> guard(out.lock);
    CHECK(!status && !(flags&kVTEncodeInfo_FrameDropped) && data && CMSampleBufferDataIsReady(data));
    auto t=CMTimeConvertScale(CMSampleBufferGetPresentationTimeStamp(data),rate,kCMTimeRoundingMethod_Default);
    CHECK(CMTIME_IS_NUMERIC(t) && t.value>=0 && size_t(t.value)<out.sample.size());
    auto& slot=out.sample[size_t(t.value)];
    CHECK(!slot);
    CFRetain(data);
    slot=data;
  }
  ~Samples() { for(auto s:sample) if(s) CFRelease(s); }
};

void paint(CVPixelBufferRef pb,bool turn) {
  OK(CVPixelBufferLockBaseAddress(pb,0));
  CHECK(CVPixelBufferGetPlaneCount(pb)==2);
  auto y=static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,0));
  auto uv=static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pb,1));
  size_t ys=CVPixelBufferGetBytesPerRowOfPlane(pb,0), pitch=CVPixelBufferGetBytesPerRowOfPlane(pb,1);
  CHECK(y && uv && ys>=width && pitch>=width);
  for(unsigned r=0;r<height;r++) {
    auto row=y+r*ys;
    std::memset(row,turn && r<40?0:160,width);
    if(turn && r>=10 && r<22) {
      std::memset(row+30,240,8);
      std::memset(row+92,240,6);
      std::memset(row+105,240,5);
    }
  }
  // An off-banner colour patch makes a U/V plane swap observable.
  for(unsigned r=0;r<height/2;r++) {
    std::memset(uv+r*pitch,128,width);
    if(r>60) for(unsigned c=0;c<width;c+=2) {
      uv[r*pitch+c]=90;
      uv[r*pitch+c+1]=170;
    }
  }
  OK(CVPixelBufferUnlockBaseAddress(pb,0));
}

void encode(Samples& out,bool software) {
  auto spec=CFDictionaryCreateMutable(nullptr,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
  CHECK(spec);
  if(software) CFDictionarySetValue(spec,kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder,kCFBooleanFalse);
  VTCompressionSessionRef enc=nullptr;
  OK(VTCompressionSessionCreate(nullptr,width,height,kCMVideoCodecType_H264,spec,nullptr,nullptr,Samples::store,&out,&enc));
  CFRelease(spec);
  OK(VTSessionSetProperty(enc,kVTCompressionPropertyKey_ProfileLevel,kVTProfileLevel_H264_Baseline_AutoLevel));
  OK(VTSessionSetProperty(enc,kVTCompressionPropertyKey_AllowFrameReordering,kCFBooleanFalse));
  OK(VTSessionSetProperty(enc,kVTCompressionPropertyKey_YCbCrMatrix,kCVImageBufferYCbCrMatrix_ITU_R_601_4));
  OK(VTSessionSetProperty(enc,kVTCompressionPropertyKey_ColorPrimaries,kCVImageBufferColorPrimaries_SMPTE_C));
  OK(VTSessionSetProperty(enc,kVTCompressionPropertyKey_TransferFunction,kCVImageBufferTransferFunction_ITU_R_709_2));
  OK(VTCompressionSessionPrepareToEncodeFrames(enc));
  for(unsigned i=0;i<out.sample.size();i++) {
    CVPixelBufferRef pb=nullptr;
    OK(CVPixelBufferCreate(nullptr,width,height,pixel,nullptr,&pb));
    paint(pb,i==0 || i==3);
    OK(VTCompressionSessionEncodeFrame(enc,pb,CMTimeMake(i,rate),CMTimeMake(1,rate),nullptr,nullptr,nullptr));
    CFRelease(pb);
  }
  OK(VTCompressionSessionCompleteFrames(enc,kCMTimeInvalid));
  VTCompressionSessionInvalidate(enc);
  CFRelease(enc);
  for(auto s:out.sample) CHECK(s);
}

Bytes annex(CMSampleBufferRef sample,bool first,bool short_prefix=false) {
  auto format=CMSampleBufferGetFormatDescription(sample);
  size_t sets=0;
  int length=0;
  OK(CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format,0,nullptr,nullptr,&sets,&length));
  CHECK(length>=1 && length<=4 && sets==2);
  Bytes out;
  auto append=[&](const uint8_t* data,size_t n) {
    if(!short_prefix) out.push_back(0);
    out.insert(out.end(),{0,0,1});
    out.insert(out.end(),data,data+n);
  };
  if(first) for(unsigned i=0;i<sets;i++) {
    const uint8_t* p;
    size_t n;
    OK(CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format,i,&p,&n,nullptr,nullptr));
    CHECK(p && n);
    append(p,n);
  }
  auto block=CMSampleBufferGetDataBuffer(sample);
  CHECK(block);
  Bytes raw(CMBlockBufferGetDataLength(block));
  OK(CMBlockBufferCopyDataBytes(block,0,raw.size(),raw.data()));
  for(size_t i=0;i<raw.size();) {
    CHECK(raw.size()-i>=size_t(length));
    size_t n=0;
    for(int k=0;k<length;k++) n=n*256u+raw[i++];
    CHECK(n && n<=raw.size()-i);
    append(raw.data()+i,n);
    i+=n;
  }
  return out;
}

void emit(const Samples& samples) {
  for(unsigned i=0;i<2;i++) {
    auto bytes=annex(samples.sample[i],i==0);
    CHECK(bytes.size() && bytes.size()<=1u<<20);
    for(int shift=24;shift>=0;shift-=8) CHECK(std::putchar(uint8_t(bytes.size()>>shift))!=EOF);
    CHECK(std::fwrite(bytes.data(),1,bytes.size(),stdout)==bytes.size());
  }
  CHECK(std::fflush(stdout)==0);
}
} // namespace

// Inject individual operating-system failures without shipping test hooks.
// All successful frames still go through the real system decoder.
namespace fault {
enum Step {
  Good, Description, Width, Height, LimitedRange, NoMatrix, OtherMatrix, Number,
  Attributes, Session, Block, Data, Sample, Decode, ReturnedFlags, NoOutput,
  Duplicate, WrongTag, CallbackError, Dropped, NoPicture, Late, Pixel, Planes,
  YWidth, YHeight, UvWidth, UvHeight, NoAttachment, WrongAttachment,
  Lock, YAddress, UvAddress, YShort, YLong, UvShort, UvLong, Unlock
};
Step step=Good;
template<class F,class... Args> OSStatus checked(Step target,F call,Args... args) {
  return step==target ? OSStatus(-1) : call(args...);
}
CMVideoDimensions dimensions(CMVideoFormatDescriptionRef d) {
  auto size=CMVideoFormatDescriptionGetDimensions(d);
  if(step==Width) ++size.width;
  if(step==Height) ++size.height;
  return size;
}
CFPropertyListRef extension(CMFormatDescriptionRef d,CFStringRef key) {
  if(step==LimitedRange && key==kCMFormatDescriptionExtension_FullRangeVideo) return kCFBooleanFalse;
  if(key==kCMFormatDescriptionExtension_YCbCrMatrix) {
    if(step==NoMatrix) return nullptr;
    if(step==OtherMatrix) return kCVImageBufferYCbCrMatrix_ITU_R_709_2;
  }
  return CMFormatDescriptionGetExtension(d,key);
}
VTDecompressionOutputCallback forward;
void receive(void* ctx,void* tag,OSStatus status,VTDecodeInfoFlags flags,
             CVImageBufferRef image,CMTime time,CMTime duration) {
  if(step==NoOutput) return;
  if(step==WrongTag) tag=nullptr;
  if(step==CallbackError) status=-1;
  if(step==Dropped) flags|=kVTDecodeInfo_FrameDropped;
  if(step==NoPicture) image=nullptr;
  if(step==Late) time=kCMTimeZero;
  if(step==Duplicate) forward(ctx,tag,status,flags,image,time,duration);
  forward(ctx,tag,status,flags,image,time,duration);
}
OSStatus create(CFAllocatorRef a,CMVideoFormatDescriptionRef f,CFDictionaryRef spec,CFDictionaryRef attrs,
                const VTDecompressionOutputCallbackRecord* rec,VTDecompressionSessionRef* out) {
  forward=rec->decompressionOutputCallback;
  VTDecompressionOutputCallbackRecord wrapped{receive,rec->decompressionOutputRefCon};
  return checked(Session,VTDecompressionSessionCreate,a,f,spec,attrs,&wrapped,out);
}
OSStatus decode(VTDecompressionSessionRef session,CMSampleBufferRef s,VTDecodeFrameFlags flags,
                void* tag,VTDecodeInfoFlags* out) {
  CHECK(!flags);
  auto status=checked(Decode,VTDecompressionSessionDecodeFrame,session,s,flags,tag,out);
  if(step==ReturnedFlags) *out|=kVTDecodeInfo_Asynchronous;
  return status;
}
size_t planeWidth(CVPixelBufferRef pb,size_t plane) {
  return step==(plane?UvWidth:YWidth) ? 0 : CVPixelBufferGetWidthOfPlane(pb,plane);
}
size_t planeHeight(CVPixelBufferRef pb,size_t plane) {
  return step==(plane?UvHeight:YHeight) ? 0 : CVPixelBufferGetHeightOfPlane(pb,plane);
}
CFTypeRef attachment(CVBufferRef pb,CFStringRef key,CVAttachmentMode* mode) {
  if(step==NoAttachment) return nullptr;
  if(step==WrongAttachment) return CFRetain(kCVImageBufferYCbCrMatrix_ITU_R_709_2);
  return CVBufferCopyAttachment(pb,key,mode);
}
void* address(CVPixelBufferRef pb,size_t plane) {
  return step==(plane?UvAddress:YAddress) ? nullptr : CVPixelBufferGetBaseAddressOfPlane(pb,plane);
}
size_t stride(CVPixelBufferRef pb,size_t plane) {
  if(step==(plane?UvShort:YShort)) return width-1;
  if(step==(plane?UvLong:YLong)) return 65537;
  return CVPixelBufferGetBytesPerRowOfPlane(pb,plane);
}
CVReturn unlock(CVPixelBufferRef pb,CVPixelBufferLockFlags flags) {
  auto status=CVPixelBufferUnlockBaseAddress(pb,flags);
  return step==Unlock ? -1 : status;
}
} // namespace fault

#define CMVideoFormatDescriptionCreateFromH264ParameterSets(...) fault::checked(fault::Description,CMVideoFormatDescriptionCreateFromH264ParameterSets,__VA_ARGS__)
#define CMVideoFormatDescriptionGetDimensions fault::dimensions
#define CMFormatDescriptionGetExtension fault::extension
#define CFNumberCreate(...) (fault::step==fault::Number?nullptr:CFNumberCreate(__VA_ARGS__))
#define CFDictionaryCreateMutable(...) (fault::step==fault::Attributes?nullptr:CFDictionaryCreateMutable(__VA_ARGS__))
#define VTDecompressionSessionCreate fault::create
#define CMBlockBufferCreateWithMemoryBlock(...) fault::checked(fault::Block,CMBlockBufferCreateWithMemoryBlock,__VA_ARGS__)
#define CMBlockBufferReplaceDataBytes(...) fault::checked(fault::Data,CMBlockBufferReplaceDataBytes,__VA_ARGS__)
#define CMSampleBufferCreateReady(...) fault::checked(fault::Sample,CMSampleBufferCreateReady,__VA_ARGS__)
#define VTDecompressionSessionDecodeFrame fault::decode
#define CVPixelBufferGetPixelFormatType(...) (fault::step==fault::Pixel?0:CVPixelBufferGetPixelFormatType(__VA_ARGS__))
#define CVPixelBufferGetPlaneCount(...) (fault::step==fault::Planes?0:CVPixelBufferGetPlaneCount(__VA_ARGS__))
#define CVPixelBufferGetWidthOfPlane fault::planeWidth
#define CVPixelBufferGetHeightOfPlane fault::planeHeight
#define CVBufferCopyAttachment fault::attachment
#define CVPixelBufferLockBaseAddress(...) fault::checked(fault::Lock,CVPixelBufferLockBaseAddress,__VA_ARGS__)
#define CVPixelBufferGetBaseAddressOfPlane fault::address
#define CVPixelBufferGetBytesPerRowOfPlane fault::stride
#define CVPixelBufferUnlockBaseAddress fault::unlock
#include "../src/f15_mac_decoder.cpp"
#undef CMVideoFormatDescriptionCreateFromH264ParameterSets
#undef CMVideoFormatDescriptionGetDimensions
#undef CMFormatDescriptionGetExtension
#undef CFNumberCreate
#undef CFDictionaryCreateMutable
#undef VTDecompressionSessionCreate
#undef CMBlockBufferCreateWithMemoryBlock
#undef CMBlockBufferReplaceDataBytes
#undef CMSampleBufferCreateReady
#undef VTDecompressionSessionDecodeFrame
#undef CVPixelBufferGetPixelFormatType
#undef CVPixelBufferGetPlaneCount
#undef CVPixelBufferGetWidthOfPlane
#undef CVPixelBufferGetHeightOfPlane
#undef CVBufferCopyAttachment
#undef CVPixelBufferLockBaseAddress
#undef CVPixelBufferGetBaseAddressOfPlane
#undef CVPixelBufferGetBytesPerRowOfPlane
#undef CVPixelBufferUnlockBaseAddress

namespace {
void reject_packing(CVPixelBufferRef pb) {
  f15_mac_i420 dst;
  std::memset(dst.bytes,0xa5,sizeof(dst.bytes));
  CHECK(!f15_mac_pack_nv12(pb,&dst));
  for(auto b:dst.bytes) CHECK(!b);
}

void packing(size_t ys,size_t pitch) {
  // Independent planes make accidental reads of padding or contiguous
  // storage assumptions visible. Every row and column has a pattern.
  Bytes y(ys*height,0xaa),uv(pitch*(height/2),0xbb);
  for(unsigned r=0;r<height;r++) for(unsigned c=0;c<width;c++)
    y[r*ys+c]=uint8_t(3*r+17*c);
  for(unsigned r=0;r<height/2;r++) for(unsigned c=0;c<width/2;c++) {
    uv[r*pitch+2*c]=uint8_t(5*r+29*c);
    uv[r*pitch+2*c+1]=uint8_t(255-uv[r*pitch+2*c]);
  }
  const auto original_y=y,original_uv=uv;
  void* planes[]={y.data(),uv.data()};
  size_t widths[]={width,width/2},heights[]={height,height/2},strides[]={ys,pitch};
  bool released=false;
  auto release=[](void* ctx,const void*,size_t,size_t,const void*[]) {
    *static_cast<bool*>(ctx)=true;
  };
  CVPixelBufferRef pb=nullptr;
  OK(CVPixelBufferCreateWithPlanarBytes(nullptr,width,height,pixel,nullptr,0,2,
      planes,widths,heights,strides,release,&released,nullptr,&pb));
  CHECK(CVPixelBufferGetBytesPerRowOfPlane(pb,0)==ys && CVPixelBufferGetBytesPerRowOfPlane(pb,1)==pitch);
  reject_packing(pb); // undeclared matrix
  CVBufferSetAttachment(pb,kCVImageBufferYCbCrMatrixKey,kCVImageBufferYCbCrMatrix_ITU_R_709_2,kCVAttachmentMode_ShouldPropagate);
  reject_packing(pb);
  CVBufferSetAttachment(pb,kCVImageBufferYCbCrMatrixKey,kCVImageBufferYCbCrMatrix_ITU_R_601_4,kCVAttachmentMode_ShouldPropagate);
  CHECK(!f15_mac_pack_nv12(pb,nullptr));
  for(int step=fault::Pixel;step<=fault::Unlock;step++) {
    fault::step=fault::Step(step);
    reject_packing(pb);
  }
  fault::step=fault::Good;
  f15_mac_i420 dst;
  CHECK(f15_mac_pack_nv12(pb,&dst)==1);
  CFRelease(pb);
  CHECK(released && y==original_y && uv==original_uv);
  for(size_t i=0;i<43200;i++) CHECK(dst.bytes[i]==uint8_t(3*(i/288)+17*(i%288)));
  for(size_t i=0;i<10800;i++) {
    auto u=uint8_t(5*(i/144)+29*(i%144));
    CHECK(dst.bytes[43200+i]==u && dst.bytes[54000+i]==255-u);
  }
}

void packing_tests() {
  reject_packing(nullptr);
  for(auto mismatch:{0,1,2}) {
    CVPixelBufferRef pb=nullptr;
    OK(CVPixelBufferCreate(nullptr,width+(mismatch==0?2:0),height+(mismatch==1?2:0),
        mismatch==2?kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange:pixel,nullptr,&pb));
    CVBufferSetAttachment(pb,kCVImageBufferYCbCrMatrixKey,kCVImageBufferYCbCrMatrix_ITU_R_601_4,kCVAttachmentMode_ShouldPropagate);
    reject_packing(pb);
    CFRelease(pb);
  }
  packing(width,width);
  packing(320,384);
}

// Fabricated headers exercise parser boundaries only. Pass actual encoded
// samples alone to CoreMedia and VideoToolbox.
struct Write {
  Bytes data;
  unsigned index=0;
  void bits(unsigned n,unsigned value) {
    for(unsigned i=n;i;i--,index++) {
      if(!(index%8)) data.push_back(0);
      data.back()|=((value>>(i-1))&1u)<<(7-index%8);
    }
  }
  void ue(unsigned value) {
    unsigned n=0;
    for(unsigned v=value+1; v>1; v>>=1) ++n;
    bits(n,0);
    bits(n+1,value+1);
  }
  Bytes nal(uint8_t kind) {
    bits(1,1);
    Bytes b{kind};
    for(auto byte:data) {
      if(b.size()>=3 && !b[b.size()-2] && !b.back() && byte<=3) b.push_back(3);
      b.push_back(byte);
    }
    return b;
  }
};
struct Spec {
  unsigned profile=100, seq=0, chroma=1, luma=0, depth=0, flags=0, frame=1;
  unsigned type=0, order=2, refs=1, gaps=0, cols=17, rows=9, progressive=1;
  unsigned crop=1, left=0, right=0, top=0, bottom=5;
};
Bytes sequence(Spec s={}) {
  Write w;
  w.bits(8,s.profile);
  w.bits(16,13);
  w.ue(s.seq);
  if(s.profile==100) {
    w.ue(s.chroma); w.ue(s.luma); w.ue(s.depth); w.bits(2,s.flags);
  }
  w.ue(s.frame); w.ue(s.type);
  if(!s.type) w.ue(s.order);
  w.ue(s.refs); w.bits(1,s.gaps); w.ue(s.cols); w.ue(s.rows);
  w.bits(1,s.progressive); w.bits(1,1); w.bits(1,s.crop);
  w.ue(s.left); w.ue(s.right); w.ue(s.top); w.ue(s.bottom);
  return w.nal(0x67);
}
Bytes picture(unsigned id=0,unsigned sps=0,unsigned groups=0,unsigned offset=1) {
  Write w;
  w.ue(id); w.ue(sps); w.bits(2,offset); w.ue(groups);
  return w.nal(0x68);
}
Bytes slice(bool key,unsigned mb=0,unsigned type=2,unsigned pps=0,unsigned frame=0,
            unsigned id=0,unsigned order=0,unsigned delta=0) {
  Write w;
  w.ue(mb); w.ue(type); w.ue(pps); w.bits(5,frame);
  if(key) w.ue(id);
  w.bits(6,order); w.ue(delta);
  return w.nal(key?0x65:0x61);
}

Bytes join(std::initializer_list<Bytes> nals) {
  Bytes data;
  for(const auto& nal:nals) {
    data.insert(data.end(),{0,0,1});
    data.insert(data.end(),nal.begin(),nal.end());
  }
  return data;
}
std::array<uint8_t,MaxBytes+MaxNals> scratch;
bool parse(const Bytes& data,Format& format) {
  Unit au;
  bool valid=au.parse(format,data.data(),unsigned(data.size()),scratch.data());
  CHECK(au.used<=data.size()+MaxNals);
  return valid;
}
bool accept(const Bytes& data,Format format={}) { return parse(data,format); }

void headers() {
  const uint8_t bytes[]={0,0,0,3,1,0,0,4};
  Header h(bytes,sizeof(bytes));
  CHECK(h.bits(24)==1 && h.bits(24)==4 && h.ue()==Invalid);
  CHECK(Header(bytes,3).ue()==Invalid);
  CHECK(Header(bytes+3,2).ue()==Invalid);

  auto s=sequence(), p=picture(), i=slice(true);
  auto changed=[](unsigned Spec::*field,unsigned value) {
    Spec spec;
    spec.*field=value;
    return sequence(spec);
  };
  using Change=std::pair<unsigned Spec::*,unsigned>;
  for(Change c:std::initializer_list<Change>{
        {&Spec::profile,99},{&Spec::seq,32},{&Spec::chroma,2},{&Spec::luma,1},
        {&Spec::depth,1},{&Spec::flags,1},{&Spec::frame,13},{&Spec::type,1},
        {&Spec::order,13},{&Spec::refs,17},{&Spec::gaps,1},{&Spec::cols,16},
        {&Spec::rows,10},{&Spec::progressive,0},{&Spec::crop,0},{&Spec::left,1},
        {&Spec::right,1},{&Spec::top,1},{&Spec::bottom,4}}) {
    CHECK(!accept(join({changed(c.first,c.second),p,i})));
  }
  CHECK(accept(join({changed(&Spec::profile,77),p,i})));
  CHECK(accept(join({s,picture(0,0,0,0),i}))); // no field offset in PPS
  Format derived;
  CHECK(parse(join({changed(&Spec::type,2),p,i}),derived));
  CHECK(parse(join({slice(false,0,0,0,1)}),derived));
  for(auto bad:{picture(256),picture(0,1),picture(0,0,1)}) CHECK(!accept(join({s,bad,i})));
  Bytes aud{9,128}, sei{6,128}, oversize(1025,0x67);
  CHECK(accept(join({aud,sei,s,p,i})));
  CHECK(!accept({0,0,0}) && !accept({0,0,0,2}));
  for(auto invalid:{join({{}}),join({{0xe7,128}}),join({sei,aud}),join({{38,128}}),
       join({{7,128}}),join({{0x6c,128}}),join({oversize}),join({i}),join({p}),
       join({s,i}),join({s,s,p,i}),join({s,p,p,i}),join({s,p,i,sei}),join({s,p,i,s}),
       join({s,p}),join({s,p,slice(false,0,0,0,0,0,1)})}) CHECK(!accept(invalid));
  auto padded=join({s,p,i});
  padded.insert(padded.end(),{0,0,0,0,0});
  CHECK(accept(padded));
  Bytes side;
  for(unsigned n=0;n<MaxNals+1;n++) side.insert(side.end(),{0,0,1,6,128});
  CHECK(!accept(side));

  Format fmt;
  CHECK(parse(join({s,p,i}),fmt));
  CHECK(accept(join({slice(true,0,7),slice(true,10,7)}),fmt));
  for(auto bad:{slice(true,180),slice(true,1),slice(true,0,1),slice(false,0,1),
       slice(true,0,2,1),slice(true,0,2,0,1),slice(true,0,2,0,0,65536),
       slice(true,0,2,0,0,0,1),slice(true,0,2,0,0,0,0,1),slice(false,0,0,0,1,0,3)}) {
    CHECK(!accept(join({bad}),fmt));
  }
  CHECK(!accept(join({i,i}),fmt));
  CHECK(!accept(join({i,slice(false,1,0)}),fmt));
  CHECK(!accept(join({i,slice(true,1,2,0,0,1)}),fmt));
  CHECK(accept(join({slice(false,0,5,0,1,0,2)}),fmt));
  CHECK(accept(join({slice(false,0,0,0,1,0,1)}),fmt));
  auto large=join({i});
  large.resize(MaxBytes,128);
  CHECK(accept(large,fmt));

  // Lock cadence, reject duplicate, skipped and reordered pictures, then
  // check wraparound of both sequence fields during a long uninterrupted GOP.
  for(unsigned step:{1,2}) {
    Format state=fmt;
    for(unsigned n=1;n<100;n++) {
      auto next=join({slice(false,0,0,0,n%32,0,n*step%64)});
      CHECK(parse(next,state));
      CHECK(!accept(next,state));
      CHECK(!accept(join({slice(false,0,0,0,(n+2)%32,0,(n+2)*step%64)}),state));
      CHECK(!accept(join({slice(false,0,0,0,(n+1)%32,0,n*step%64)}),state));
    }
    CHECK(parse(join({i}),state));
    CHECK(parse(join({slice(false,0,0,0,1,0,3-step)}),state));
  }
}

void exercise(const Samples& samples) {
  auto api=f15_mac_config_init().decoder;
  auto d=api.open(nullptr);
  CHECK(d);
  auto first=annex(samples.sample[0],true);
  auto p=annex(samples.sample[1],false);
  f15_cp_picture pic{};
  auto decode=[&](const Bytes& data) { return api.decode(d,data.data(),unsigned(data.size()),&pic); };
  CHECK(api.decode(nullptr,first.data(),unsigned(first.size()),&pic)==-1);
  CHECK(api.decode(d,first.data(),unsigned(first.size()),nullptr)==-1);
  CHECK(api.decode(d,nullptr,0,&pic)==-1);
  CHECK(api.decode(d,first.data(),MaxBytes+1,&pic)==-1);
  CHECK(decode(p)==-1);
  for(unsigned prefix_size:{4,3}) for(unsigned i=0;i<samples.sample.size();i++) {
    auto packet=annex(samples.sample[i],i==0,prefix_size==3);
    CHECK(decode(packet)==1);
    CHECK(pic.y && pic.u && pic.v && pic.w==width && pic.h==height && pic.ys==width && pic.uvs==width/2);
    CHECK(pic.y_bytes==43200 && pic.u_bytes==10800 && pic.v_bytes==10800);
    if(i==0 || i==3) CHECK(pic.y[0]<16 && pic.y[12*width+34]>205);
    else CHECK(pic.y[0]>130 && pic.y[12*width+34]<190);
    CHECK(pic.u[70*width/2+20]<112 && pic.v[70*width/2+20]>148);
  }
  for(int step=fault::Description;step<=fault::Unlock;step++) {
    fault::step=fault::Step(step);
    pic={};
    CHECK(decode(first)==-1);
    CHECK(!pic.y && !pic.w);
    fault::step=fault::Good;
    CHECK(decode(p)==-1);
  }
  CHECK(decode(first)==1);
  CHECK(decode({0,0,1,1})==-1);
  CHECK(decode(p)==-1);
  CHECK(decode(first)==1 && decode(p)==1);
  api.close(d);
}
} // namespace

int main(int argc,char** argv) {
  Samples hardware;
  encode(hardware,false);
  if(argc==2 && !std::strcmp(argv[1],"--emit")) { emit(hardware); return 0; }
  CHECK(argc==1);
  packing_tests();
  headers();
  exercise(hardware);
  Samples software;
  encode(software,true);
  exercise(software);
  std::puts("Mac decoder: synthetic 3- and 4-byte Annex B streams, I420, restart and OS failure tests passed.");
}
