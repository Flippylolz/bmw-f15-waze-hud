// One serial route on a host. The owner supplies the phone, decoder and
// clusterhud bindings. This header imports no transport or receiver.
#pragma once
#include "f15_carplay_frames.hpp"
#include "f15_rescue.h"

namespace f15 {
// Function references match the public C signatures, including the opaque
// client handle. This client must be dedicated to the secondary HUD map.
struct HudClient {
  decltype(chs_open)& open;
  decltype(chs_close)& close;
  decltype(chs_poll)& poll;
  decltype(chs_caps)& caps;
  decltype(chs_bitmap_probe)& probe;
  decltype(chs_claim)& claim;
  decltype(chs_release)& release;
  decltype(chs_bitmap)& bitmap;
};

struct SecondaryPlan {
  uint64_t session;
  unsigned stream;
  Layout layout;
  const char* url;
  bool dark;
  Request mode;
  uint8_t destination; // clusterhud display ID
};

// An observation of the active stream, separate from the requested plan.
// A successful begin alone cannot establish what the provider negotiated.
enum class SecondaryStatus { Missing, Pending, Confirmed };
enum class SecondaryView { Unknown, TopAlignedGuidance, MapOnly, InstructionCard };
struct SecondaryReceipt {
  SecondaryStatus status;
  uint64_t session, observed_ms;
  unsigned stream;
  Feed feed;
  Request mode;
  SecondaryView view;
  Layout layout;
  bool dark;
  uint8_t destination;
};

struct SecondaryProvider {
  void* context;
  bool (&begin)(void*,const SecondaryPlan&);
  void (&end)(void*,uint64_t);
  void (*keyframe)(void*,uint64_t); // optional
  SecondaryReceipt (*readback)(void*,uint64_t now)=nullptr;
};

// Optional. A borrowed H264Pic has no allocation sizes. The decoder owner
// must also expose the readable extent from each returned plane pointer.
struct AnnexBDecoder {
  // The upstream decoder opens without arguments. A callback host can
  // instead bind one context per session without a global current decoder.
  struct Open {
    Open(decltype(h264swOpen)& direct) : plain(direct) {}
    Open(void* ctx,void* (&create)(void*)) : context(ctx),factory(create) {}
    void* operator()() const { return plain ? plain() : factory(context); }
   private:
    decltype(h264swOpen)* plain=nullptr;
    void* context=nullptr;
    void* (*factory)(void*)=nullptr;
  } open;
  decltype(h264swClose)& close;
  decltype(h264swDecode)& decode;
  PlaneBytes (&readable)(void*,const H264Pic&);
};
struct AccessUnit {
  uint64_t session;
  unsigned stream;
  uint64_t captured_ms;
  const uint8_t* data;
  size_t bytes;
};

class CarPlay {
 public:
  enum : unsigned { Secondary=111, MaxUnit=1u<<20, OpenMs=3000, RetryMs=20, KeyMs=2000 };
  CarPlay(uint64_t session,Request mode,bool selected,const HudClient& client,
          const SecondaryProvider& provider,const AnnexBDecoder* decoder=nullptr,
          f15_rescue rescue={})
    : id(session), request(mode), enabled(selected), hud(client), source(provider),
      codec(decoder), sink(rescue), frames(session,{this,send,withdraw,nullptr}) {}
  ~CarPlay() noexcept { if (running) finish(Delivery::Ended); }
  bool active() const noexcept { return running; }
  // Read between serial dispatches, using the same clock as step(). Opening
  // a menu cannot poll the provider, advance the route or renew a turn.
  uint64_t guidance_expires_ms(uint64_t now) const noexcept {
    if (dispatching || !running || now<clock) return 0;
    const uint64_t until=frames.shown_until_ms();
    return now<until ? until : 0;
  }
  const f15_incident& last_incident() const noexcept { return last; }
  bool incident_saved() const noexcept { return saved; }
  CarPlay(const CarPlay&)=delete;
  CarPlay& operator=(const CarPlay&)=delete;

  // Invoke with no sample for setup and regular timer ticks. waze_route is
  // positive, current evidence from the session owner, never a pixel guess.
  Delivery step(uint64_t now,bool waze_route,const Decoded* frame=nullptr) noexcept {
    return run(now,waze_route,frame,nullptr);
  }

  // An upstream readUnit() result, without its four-byte length prefix.
  Delivery unit(uint64_t now,bool waze_route,const AccessUnit& au) noexcept {
    return run(now,waze_route,nullptr,&au);
  }

 private:
  // One boundary for setup, timers and both input modes. A callback cannot
  // re-enter and resubmit a unit or make a second attempt at a failed send.
  Delivery run(uint64_t now,bool route,const Decoded* frame,const AccessUnit* au) noexcept {
    if (dispatching) return Delivery::Ignored;
    dispatching=true;
    Delivery result;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    try {
#endif
      result=process(now,route,frame,au);
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      result=finish(Delivery::Rejected,F15_REASON_EXCEPTION);
    }
#endif
    dispatching=false;
    return result;
  }

  Delivery process(uint64_t now,bool waze_route,const Decoded* frame,const AccessUnit* au) {
    auto state=prepare(now,waze_route);
    if (state!=Delivery::Waiting && (state!=Delivery::Negotiating || !confirmed)) return state;
    const bool newer=au
        ? au->session==id && au->stream==Secondary && au->captured_ms>watermark
        : frame && frame->session==id && frame->feed==Feed::Secondary && frame->captured_ms>watermark;
    if (state==Delivery::Negotiating) {
      // Reopening our own display client does not restart the decoder.
      // Discard pictures captured through this tick only when an actual
      // picture or unit arrived while the display was unavailable.
      if (newer && (!frame || frame->status!=0)) watermark=clock;
      return state;
    }
    stage=F15_STAGE_DECODE;
    // A discarded callback advances time but cannot flush a pending card.
    if (!newer) return receive(nullptr,!frame && !au);
    if (au) return compressed(*au);
    if (codec) return finish(Delivery::Rejected,F15_REASON_INVALID);
    return receive(frame);
  }

  Delivery compressed(const AccessUnit& au) {
    if (!codec) return finish(Delivery::Rejected,F15_REASON_INVALID);
    H264Pic picture{};
    Decoded in{id,Feed::Secondary,au.captured_ms,-2,&picture,{}};
    if (au.captured_ms<=clock && clock-au.captured_ms<MaxAgeMs && annex(au)) {
      // A decoder may accept a complete unit without producing a picture.
      // Do not feed the same bytes again or let a duplicate refresh its age.
      watermark=au.captured_ms;
      in.status=codec->decode(decoder,au.data,unsigned(au.bytes),&picture);
      if (in.status==1) in.capacity=codec->readable(decoder,picture);
      // A decoder may return no picture, skipping the display callbacks.
      if (!display_ready()) return finish_display();
    }
    return receive(&in);
  }

  const uint64_t id;
  const Request request;
  const bool enabled;
  const HudClient hud;
  const SecondaryProvider source;
  const AnnexBDecoder* const codec;
  const f15_rescue sink;
  f15_incident last{};
  uint32_t stage=F15_STAGE_SETUP;
  bool saved=false, dispatching=false;
  BitmapStream frames;
  Selection cfg{};
  chs_t* client=nullptr;
  void* decoder=nullptr;
  bool running=true, started=false, claimed=false, owner=false;
  bool acquiring=true, confirmed=false, paused=false, key_asked=false;
  Delivery display_result=Delivery::Waiting;
  uint32_t generation=0, claim_flags=0;
  unsigned key_tries=0;
  uint64_t clock=0, opened=0, observed=0, watermark=0, last_picture=0, last_key=0, tried=0;

  static bool annex(const AccessUnit& au) {
    const auto* p=au.data;
    if (!p || au.bytes<4 || au.bytes>MaxUnit || p[0] || p[1]) return false;
    return p[2]==1 || (!p[2] && au.bytes>=5 && p[3]==1);
  }
  static bool our_name(const char* name) {
    return memcmp(name,"carplay-video",sizeof("carplay-video"))==0;
  }

  void report(uint32_t where,uint32_t why) noexcept {
    const f15_incident event{F15_INCIDENT_ABI,F15_AREA_CARPLAY,where,why,clock};
    last=event;
    saved=false;
    saved=f15_rescue_save(sink,&event)!=0;
  }

  template<typename Action> bool cleanup(Action action) noexcept {
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    try {
#endif
      action();
      return true;
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions)
    } catch (...) {
      report(F15_STAGE_SHUTDOWN,F15_REASON_EXCEPTION);
      return false;
    }
#endif
  }

  void close_client() {
    stage=F15_STAGE_SHUTDOWN;
    auto* handle=client;
    client=nullptr;
    hud.close(handle);
  }

  Delivery finish(Delivery result,uint32_t reason=0) noexcept {
    const auto primary=stage;
    running=false;
    // Occupied forgets the frame without a clear, release or callback.
    // The dedicated client's close gives up this session's claims only.
    cfg.state=State::Occupied;
    frames.step(cfg,nullptr,clock);
    // Detach before the callback. A throw cannot tell us whether the
    // provider already closed the handle. Always attempt the other closes.
    bool clean=true;
    if (started) {
      started=false;
      clean &= cleanup([this]{ source.end(source.context,id); });
    }
    if (decoder) {
      auto* handle=decoder;
      decoder=nullptr;
      clean &= cleanup([this,handle]{ codec->close(handle); });
    }
    if (client) clean &= cleanup([this]{ close_client(); });
    // Preserve the cause even for sinks that retain only the last event.
    if (reason) report(primary,reason);
    return clean ? result : Delivery::Rejected;
  }

  Delivery events() {
    // Limit a faulty provider. Never send while events might remain unread.
    for (unsigned i=0;i<32;i++) {
      struct chs_event ev{};
      int r=hud.poll(client,&ev);
      if (r==0) return Delivery::Waiting;
      if (r!=1 || ev.type==CHS_EV_REFUSED) return Delivery::Rejected;
      if (ev.type==CHS_EV_RESTARTED || ev.type==CHS_EV_CAPS_CHANGED)
        return Delivery::Yielded;
      if (ev.display!=CHS_DISPLAY_HUD) continue;
      if (ev.type==CHS_EV_FACTORY && ev.detail) return Delivery::Yielded;
      if (ev.area!=CHS_AREA_MAP) continue;
      if (ev.type==CHS_EV_PREEMPTED) return Delivery::Yielded;
      if (ev.type==CHS_EV_OWNED || ev.type==CHS_EV_RESUMED) {
        if (!claimed || (ev.detail & CHS_EVD_OVERLAY) || !our_name(ev.app)) return Delivery::Yielded;
        owner=true;
      }
      if (ev.type==CHS_EV_BITMAP_FREE) paused=false;
    }
    return Delivery::Rejected;
  }

  // A takeover can arrive while a provider or decoder is running. Check
  // again before each claim, submission and release. A terminal result
  // blocks further display operations until the frame callback unwinds.
  bool display_ready() {
    stage=F15_STAGE_DISPLAY;
    display_result=events();
    return display_result==Delivery::Waiting;
  }

  Delivery finish_display() {
    return finish(display_result,display_result==Delivery::Rejected ? F15_REASON_FAILURE : 0);
  }

  Delivery prepare(uint64_t now,bool guiding) {
    if (!running) return Delivery::Ignored;
    stage=F15_STAGE_CLOCK;
    if (now<clock) return finish(Delivery::Ended,F15_REASON_INVALID);
    clock=now;
    if (!guiding) return finish(Delivery::Ended);
    stage=F15_STAGE_SETUP;
    if (!client) {
      if (!id || !enabled || (request!=Request::WazeNormal && request!=Request::WazeFull))
        return finish(Delivery::Rejected);
      if (!source.readback) {
        stage=F15_STAGE_SOURCE;
        return finish(Delivery::Rejected,F15_REASON_UNVERIFIED);
      }
      client=hud.open("carplay-video",CHS_ABI);
      if (!client) return finish(Delivery::Rejected,F15_REASON_FAILURE);
      opened=clock;
    }
    if (acquiring && clock-opened>=OpenMs) return finish(Delivery::Rejected,F15_REASON_TIMEOUT);
    if (!display_ready()) return finish_display();
    struct chs_caps caps{};
    struct chs_bitmap_info info{};
    int r=hud.caps(client,&caps);
    if (r==CHS_OK) {
      // An app name alone is insufficient. Only a session-specific OWNED or
      // RESUMED event can account for our own claim in the cached snapshot.
      auto& display=caps.display[CHS_DISPLAY_HUD];
      auto& area=display.area[CHS_AREA_MAP];
      if (owner && area.owner_level==1 && our_name(area.owner)) area.owner_level=255;
      if (caps.size!=sizeof caps || memcmp(caps.family,"bmw-f15-6wa",sizeof("bmw-f15-6wa")) ||
          display.factory || area.owner_level!=255 ||
          display.area[CHS_AREA_GUIDANCE].owner_level!=255)
        return finish(Delivery::Yielded);
      r=hud.probe(client,CHS_DISPLAY_HUD,CHS_AREA_MAP,&info);
    }
    if (r==CHS_E_PENDING && acquiring) return Delivery::Negotiating;
    if (r!=CHS_OK) return finish(Delivery::Rejected,F15_REASON_FAILURE);
    cfg=negotiate(caps,info,request,enabled);
    // Keep an ordinary, exclusive bitmap claim. Older services expect zero flags.
    const uint32_t flags=(caps.features & CHS_FEAT_OVERLAY) ? CHS_CLAIM_NO_OVERLAY : 0;
    if (cfg.state!=State::Ready || (started && (generation!=caps.generation || claim_flags!=flags)))
      return finish(Delivery::Yielded);
    if (started) return verify_plan();
    claim_flags=flags;
    if (codec) {
      stage=F15_STAGE_DECODE;
      decoder=codec->open();
      if (!decoder) return finish(Delivery::Rejected,F15_REASON_FAILURE);
    }
    const SecondaryPlan plan{id,Secondary,cfg.plan,
      "maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no",
      true,request,CHS_DISPLAY_HUD};
    // A throwing begin may already have registered the request. Its
    // session ID is available for a single best-effort cancellation.
    stage=F15_STAGE_SOURCE;
    started=true;
    started=source.begin(source.context,plan);
    if (!started) return finish(Delivery::Rejected,F15_REASON_FAILURE);
    generation=caps.generation;
    observed=clock; // reject observations made before this request
    return verify_plan();
  }

  Delivery verify_plan() {
    stage=F15_STAGE_SOURCE;
    const auto r=source.readback(source.context,clock);
    // Initial confirmation and idle ticks can both end without drawing.
    if (!display_ready()) return finish_display();
    stage=F15_STAGE_SOURCE;
    if (!confirmed && r.status==SecondaryStatus::Pending) return Delivery::Negotiating;
    const auto& actual=r.layout;
    const auto& expected=cfg.plan;
    // Recheck even on timer ticks. A changed provider cannot flush a
    // pending picture from a previous layout or an unrelated screen.
    if (r.status!=SecondaryStatus::Confirmed || r.session!=id ||
        r.observed_ms<observed || r.observed_ms>clock || clock-r.observed_ms>=MaxAgeMs ||
        r.stream!=Secondary || r.feed!=Feed::Secondary || r.mode!=request ||
        r.view!=SecondaryView::TopAlignedGuidance || !r.dark || r.destination!=CHS_DISPLAY_HUD ||
        actual.phone_w!=expected.phone_w || actual.phone_h!=expected.phone_h ||
        actual.output_w!=expected.output_w || actual.output_h!=expected.output_h ||
        actual.x!=expected.x || actual.y!=expected.y)
      return finish(Delivery::Rejected,F15_REASON_UNVERIFIED);
    observed=r.observed_ms;
    acquiring=false;
    if (confirmed) return Delivery::Waiting;
    confirmed=true;
    last_picture=watermark=clock;
    return Delivery::Ready;
  }

  Delivery receive(const Decoded* in,bool retry=true) {
    stage=F15_STAGE_RENDER;
    const auto result=frames.step(cfg,in,clock,false,retry);
    if (display_result!=Delivery::Waiting) return finish_display();
    if (frames.encoding_failed()) {
      stage=F15_STAGE_ENCODE;
      return finish(Delivery::Rejected,F15_REASON_FAILURE);
    }
    const bool decoder_error=in && in->status==-1;
    if (decoder_error) report(F15_STAGE_DECODE,F15_REASON_FAILURE);
    else if (result==Delivery::Rejected) report(F15_STAGE_INPUT,F15_REASON_INVALID);
    // A valid picture can withdraw the previous turn. Count it toward
    // decoder health even when there is no longer a card to display.
    if (in && in->status==1 && result!=Delivery::Rejected) {
      watermark=last_picture=in->captured_ms;
      key_tries=0;
    }
    // A blank orders pictures by capture time. Failure and expiry instead
    // invalidate everything already captured, including a busy replacement.
    if (result==Delivery::Rejected || frames.expired()) watermark=clock;
    if (source.keyframe && client && ((in && in->status<0) || clock-last_picture>=KeyMs) &&
        (!key_asked || clock-last_key>=KeyMs)) {
      // A late event from withdrawal or error reporting cancels recovery.
      if (!display_ready()) return finish_display();
      stage=F15_STAGE_SOURCE;
      if (key_tries==3) return finish(Delivery::Rejected,F15_REASON_TIMEOUT);
      ++key_tries;
      key_asked=true;
      last_key=clock;
      source.keyframe(source.context,id);
    }
    return result;
  }

  static int send(void* context,const struct chs_bitmap& b) {
    auto& s=*static_cast<CarPlay*>(context);
    if (!s.display_ready()) return -1;
    if (s.paused && s.clock-s.tried<RetryMs) return 0;
    int r=CHS_OK;
    if (!s.claimed) {
      // The service arbitrates fresh content. Waiting for OWNED before
      // sending the first card would deadlock an otherwise free area.
      r=s.hud.claim(s.client,CHS_DISPLAY_HUD,CHS_AREA_MAP,CHS_KIND_BITMAP,s.claim_flags);
      s.claimed=r==CHS_OK;
      if (s.claimed && !s.display_ready()) return -1;
    }
    if (r==CHS_OK) r=s.hud.bitmap(s.client,CHS_DISPLAY_HUD,CHS_AREA_MAP,&b);
    s.paused=r==CHS_E_BUSY || r==CHS_E_PENDING;
    s.tried=s.clock;
    if (s.paused) return 0;
    if (r==CHS_OK) return 1;
    s.display_result=Delivery::Rejected;
    return -1;
  }
  static void withdraw(void* context) {
    auto& s=*static_cast<CarPlay*>(context);
    if (s.display_result!=Delivery::Waiting || s.frames.encoding_failed()) return;
    if (s.claimed) {
      if (!s.display_ready()) return;
      if (s.hud.release(s.client,CHS_DISPLAY_HUD,CHS_AREA_MAP)!=CHS_OK) {
        s.display_result=Delivery::Rejected;
        return;
      }
    }
    // The client may cache its own map ownership for five seconds.
    // Reacquire fresh capabilities after a known owner releases its card.
    if (s.owner) {
      s.close_client();
      s.acquiring=true;
    }
    s.owner=s.paused=s.claimed=false;
  }
};
}  // namespace f15
