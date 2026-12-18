// One provider-backed host session. No transport, shared context or worker.
#include "f15_carplay_host.h"
#include "f15_carplay.hpp"
#include <new>

namespace {
using namespace f15;

static_assert(F15_CP_STREAM==unsigned(CarPlay::Secondary) &&
              F15_CP_WAZE_NORMAL==unsigned(Request::WazeNormal) &&
              F15_CP_WAZE_FULL==unsigned(Request::WazeFull), "C request mapping changed");
static_assert(F15_CP_IGNORED==unsigned(Delivery::Ignored) && F15_CP_WAITING==unsigned(Delivery::Waiting) &&
              F15_CP_BUSY==unsigned(Delivery::Busy) && F15_CP_SENT==unsigned(Delivery::Sent) &&
              F15_CP_CLEARED==unsigned(Delivery::Cleared) && F15_CP_REJECTED==unsigned(Delivery::Rejected) &&
              F15_CP_YIELDED==unsigned(Delivery::Yielded) && F15_CP_ENDED==unsigned(Delivery::Ended) &&
              F15_CP_NEGOTIATING==unsigned(Delivery::Negotiating) && F15_CP_READY==unsigned(Delivery::Ready),
              "C delivery mapping changed");

Request request(uint32_t mode) {
  if (mode==F15_CP_WAZE_NORMAL) return Request::WazeNormal;
  if (mode==F15_CP_WAZE_FULL) return Request::WazeFull;
  return Request::Disabled;
}

bool valid(const f15_cp_config& c) {
  const auto expected=f15_cp_config_init();
  if (c.abi!=expected.abi || c.size!=expected.size || !c.session || c.selected!=1 ||
      request(c.mode)==Request::Disabled || !c.begin || !c.end || !c.readback) return false;
  const auto& h=c.hud;
  if (!h.open || !h.close || !h.poll || !h.caps || !h.probe || !h.claim || !h.release || !h.bitmap)
    return false;
  const auto& d=c.decoder;
  return bool(d.open)==bool(d.close) && bool(d.open)==bool(d.decode);
}

H264Pic planes(const f15_cp_picture& p) {
  return {p.y,p.u,p.v,p.w,p.h,p.ys,p.uvs};
}
PlaneBytes limits(const f15_cp_picture& p) {
  return {p.y_bytes,p.u_bytes,p.v_bytes};
}

struct Instance {
  const f15_cp_config api;
  bool busy=false;
  void* handle=nullptr;
  PlaneBytes capacity{};
  const AnnexBDecoder codec;
  CarPlay player;

  explicit Instance(const f15_cp_config& c) noexcept
    : api(c), codec{{this,open_decoder},close_decoder,decode,readable},
      player(c.session,request(c.mode),true,
             {*c.hud.open,*c.hud.close,*c.hud.poll,*c.hud.caps,*c.hud.probe,
              *c.hud.claim,*c.hud.release,*c.hud.bitmap},
             {this,begin,end,c.keyframe ? keyframe : nullptr,readback},
             c.decoder.open ? &codec : nullptr,c.rescue) {}

  static bool begin(void* ctx,const SecondaryPlan& p) {
    const auto& c=static_cast<Instance*>(ctx)->api;
    const auto& l=p.layout;
    const f15_cp_plan plan{p.session,p.stream,unsigned(p.mode),p.dark,p.destination,
                           {l.phone_w,l.phone_h,l.output_w,l.output_h,l.x,l.y},p.url};
    return c.begin(c.context,&plan)==1;
  }
  static void end(void* ctx,uint64_t session) {
    const auto& c=static_cast<Instance*>(ctx)->api;
    c.end(c.context,session);
  }
  static void keyframe(void* ctx,uint64_t session) {
    const auto& c=static_cast<Instance*>(ctx)->api;
    c.keyframe(c.context,session);
  }
  static SecondaryReceipt readback(void* ctx,uint64_t now) {
    const auto& c=static_cast<Instance*>(ctx)->api;
    f15_cp_receipt r{};
    const int status=c.readback(c.context,now,&r);
    if (status==F15_CP_PENDING) {
      SecondaryReceipt waiting{};
      waiting.status=SecondaryStatus::Pending;
      return waiting;
    }
    // Reject wide/unknown values before converting to the narrower core types.
    if (status!=F15_CP_CONFIRMED || r.feed!=F15_CP_SECONDARY || r.view!=F15_CP_TOP_ALIGNED ||
        r.destination!=CHS_DISPLAY_HUD || r.dark!=1) return {};
    const auto& l=r.layout;
    return {SecondaryStatus::Confirmed,r.session,r.observed_ms,r.stream,Feed::Secondary,
            request(r.mode),SecondaryView::TopAlignedGuidance,
            {l.phone_w,l.phone_h,l.output_w,l.output_h,l.x,l.y},true,CHS_DISPLAY_HUD};
  }
  static void* open_decoder(void* ctx) {
    auto& s=*static_cast<Instance*>(ctx);
    s.handle=s.api.decoder.open(s.api.context);
    return s.handle ? ctx : nullptr;
  }
  static void close_decoder(void* ctx) {
    auto& s=*static_cast<Instance*>(ctx);
    auto* handle=s.handle;
    s.handle=nullptr;
    s.api.decoder.close(handle);
  }
  static int decode(void* ctx,const unsigned char* data,unsigned n,H264Pic* out) {
    auto& s=*static_cast<Instance*>(ctx);
    f15_cp_picture p{};
    const int status=s.api.decoder.decode(s.handle,data,n,&p);
    if (status==1) {
      *out=planes(p);
      s.capacity=limits(p);
    }
    return status;
  }
  static PlaneBytes readable(void* ctx,const H264Pic&) {
    return static_cast<Instance*>(ctx)->capacity;
  }
};

static_assert(sizeof(Instance)<=F15_CP_BYTES, "Increase f15_cp_host storage");
static_assert(alignof(f15_cp_host)>=alignof(Instance) &&
              offsetof(f15_cp_host,storage)%alignof(Instance)==0, "Misaligned C storage");

Instance* available(f15_cp_host* h) {
  if (!h || h->instance!=h->storage.bytes) return nullptr;
  auto* s=static_cast<Instance*>(h->instance);
  return s->busy ? nullptr : s;
}

uint32_t dispatch(f15_cp_host* h,uint64_t now,uint32_t route,
                  const f15_cp_frame* frame,const f15_cp_packet* packet) {
  auto* s=available(h);
  if (!s) return F15_CP_IGNORED;
  s->busy=true;
  const bool active=route==F15_CP_WAZE_ACTIVE;
  Delivery result;
  if (packet) {
    // Mismatched tags can advance age but never consume or retry a picture.
    const auto stream=packet->feed==F15_CP_SECONDARY ? packet->stream : 0u;
    result=s->player.unit(now,active,{packet->session,stream,packet->captured_ms,
                                     packet->data,packet->bytes});
  } else if (frame) {
    const bool secondary=frame->feed==F15_CP_SECONDARY && frame->stream==F15_CP_STREAM;
    H264Pic image{};
    Decoded input{frame->session,secondary ? Feed::Secondary : Feed::Centre,
                  frame->captured_ms,frame->status,&image,{}};
    if (frame->status==1) {
      image=planes(frame->picture);
      input.capacity=limits(frame->picture);
    }
    result=s->player.step(now,active,&input);
  } else {
    result=s->player.step(now,active);
  }
  s->busy=false;
  return unsigned(result);
}
} // namespace

extern "C" {
int f15_cp_open(f15_cp_host* h,const f15_cp_config* c) {
  if (!h || h->instance || !c || !valid(*c)) return 0;
  h->instance=new (h->storage.bytes) Instance(*c);
  return 1;
}
uint32_t f15_cp_step(f15_cp_host* h,uint64_t now,uint32_t route,const f15_cp_frame* frame) {
  return dispatch(h,now,route,frame,nullptr);
}
uint32_t f15_cp_unit(f15_cp_host* h,uint64_t now,uint32_t route,const f15_cp_packet* packet) {
  return dispatch(h,now,route,nullptr,packet);
}
int f15_cp_active(f15_cp_host* h) {
  auto* s=available(h);
  return s && s->player.active();
}
int f15_cp_incident(f15_cp_host* h,f15_incident* out,uint32_t* saved) {
  auto* s=available(h);
  if (!s || !out || !saved || !s->player.last_incident().version) return 0;
  *out=s->player.last_incident();
  *saved=s->player.incident_saved();
  return 1;
}
int f15_cp_close(f15_cp_host* h) {
  auto* s=available(h);
  if (!s) return 0;
  h->instance=h; // reject recursive access throughout destructor callbacks
  s->~Instance();
  volatile unsigned char* bytes=h->storage.bytes;
  for (size_t i=0;i<sizeof h->storage.bytes;++i) bytes[i]=0;
  h->instance=nullptr;
  return 1;
}
}
