// One serial controller per host session. The provider owns all I/O.
#pragma once
#include <stdint.h>

namespace f15 {
namespace controls {
constexpr uint64_t FreshMs=2000;

// Menu choices only. Never pass these ordinals through to a vehicle.
enum class Choice : uint8_t {
  Unknown, Auto, Open, Closed, Map1, Map2, Map3, Map4, SoundOff, SoundOn,
  BurbleOff, Burble4, Burble8, Burble12
};
enum class Position : uint8_t { Unknown, Open, Closed };
enum class Status : uint8_t {
  Unavailable, Ready, Unsupported, Missing, Locked, Pending, Accepted, Verified,
  Failed, Stale, Cancelled, Unchanged
};

inline uint32_t bit(Choice choice) {
  if (choice==Choice::Unknown || choice>Choice::Burble12) return 0;
  return uint32_t(1) << unsigned(choice);
}

struct Snapshot {
  // Session increases on reconnect. Sequence increases for each new read.
  uint64_t session=0, sequence=0, captured_ms=0;
  // A nonzero epoch identifies a matched live calibration and its options.
  uint64_t profile=0;
  bool parked=false, ignition_on=false, engine_off=false;
  uint32_t supported=0;
  Choice flap=Choice::Unknown, map=Choice::Unknown;
  Choice sound=Choice::Unknown, burble=Choice::Unknown;
  Position position=Position::Unknown; // independent actuator measurement only
};

struct Request {
  uint64_t session=0, sequence=0, ticket=0;
  Choice choice=Choice::Unknown;
};
struct Reply {
  uint64_t session=0, ticket=0;
  bool accepted=false;
};
struct Provider {
  void* context=nullptr;
  bool (*read)(void*,uint64_t now_ms,Snapshot& out)=nullptr;
  Reply (*submit)(void*,const Request&)=nullptr;
};

// Provider callbacks are synchronous and must not re-enter this object.
// The provider must check the same session, sequence and interlocks at use.
class Controller {
 public:
  explicit Controller(Provider provider) : io(provider) {}
  Controller(const Controller&)=delete;
  Controller& operator=(const Controller&)=delete;

  Status status() const { return state; }
  const Snapshot& snapshot() const { return view; }
  Choice choice() const { return target; }
  uint64_t ticket() const { return state==Status::Pending ? serial : 0; }
  bool supports(Choice c) const { return capability(c)==Status::Ready; }

  Status disconnect() {
    retired=session;
    return hide();
  }
  // A display can lose focus while its provider stays connected. Forget
  // the displayed value but retain the high-water marks for the next read.
  Status hide() {
    target=Choice::Unknown;
    return forget(Status::Unavailable);
  }
  Status cancel() {
    if (state!=Status::Pending) return state;
    target=Choice::Unknown;
    return state=Status::Cancelled;
  }
  // A manual refresh invalidates any previous confirmation or readback.
  Status refresh(uint64_t now) {
    target=Choice::Unknown;
    return sample(now);
  }
  // The host can advance deadlines between user actions without doing I/O.
  Status tick(uint64_t now) {
    if (now<clock) return forget(Status::Stale);
    clock=now;
    if (state==Status::Pending || state==Status::Accepted) {
      if (now-started>=(state==Status::Pending ? 10000u : 5000u))
        return forget(Status::Stale);
    } else if (view.session && now-view.captured_ms>=FreshMs) {
      return forget(Status::Stale);
    }
    return state;
  }
  Status propose(Choice c,uint64_t now) {
    tick(now);
    if (state==Status::Accepted) return state;
    if (!view.session) return state;
    if (now-view.captured_ms>=FreshMs) return forget(Status::Stale);
    target=bit(c) ? c : Choice::Unknown;
    if (!io.submit) return state=Status::Unavailable;
    if (!safe(view)) return state=Status::Locked;
    state=capability(c);
    if (state!=Status::Ready) return state;
    if (reported()==target)
      return state=contradiction() ? Status::Failed : Status::Unchanged;
    ++serial;
    started=now;
    return state=Status::Pending;
  }
  Status confirm(uint64_t token,uint64_t now) {
    if (tick(now)!=Status::Pending) return state;
    if (token!=serial) return forget(Status::Stale);

    // Consume this ticket before calling the provider, even if the read fails.
    const Snapshot previous=view;
    const Choice old=reported();
    if (sample(now,started)!=Status::Ready) return state;
    if (view.profile!=previous.profile || view.supported!=previous.supported ||
        view.map!=previous.map || reported()!=old)
      return forget(Status::Stale);

    const Request command{view.session,view.sequence,token,target};
    Reply reply=io.submit(io.context,command);
    if (reply.session!=command.session || reply.ticket!=command.ticket)
      return forget(Status::Stale);
    if (!reply.accepted) return forget(Status::Failed);
    started=now;
    return state=Status::Accepted;
  }
  // Acknowledgement alone never updates the displayed mode or position.
  Status verify(uint64_t now) {
    if (tick(now)!=Status::Accepted) return state;
    const Snapshot previous=view;
    if (sample(now,started)!=Status::Ready) return state;
    if (view.profile!=previous.profile || !supports(target) ||
        (target>=Choice::BurbleOff && previous.map!=view.map))
      return forget(Status::Stale);
    if (reported()==Choice::Unknown) return state=Status::Missing;
    if (reported()!=target || contradiction()) return state=Status::Failed;
    return state=Status::Verified;
  }

 private:
  const Provider io;
  Snapshot view{};
  Choice target=Choice::Unknown;
  Status state=Status::Unavailable;
  uint64_t clock=0, started=0, serial=0;
  uint64_t retired=0, session=0, last_read=0, captured=0;

  Status forget(Status why) {
    view=Snapshot{};
    return state=why;
  }
  static bool safe(const Snapshot& s) {
    return s.parked && s.ignition_on && s.engine_off;
  }
  bool contradiction() const {
    return (target==Choice::Open && view.position==Position::Closed) ||
           (target==Choice::Closed && view.position==Position::Open);
  }
  static bool member(Choice c,Choice low,Choice high) {
    return c==Choice::Unknown || (c>=low && c<=high);
  }
  Status sample(uint64_t now,uint64_t earliest=0) {
    state=Status::Unavailable;
    if (now<clock) return forget(Status::Stale);
    clock=now;
    Snapshot next{};
    if (!io.read || !io.read(io.context,now,next)) return forget(Status::Unavailable);
    if (next.session<=retired || next.session<session || !next.sequence || next.captured_ms>now ||
        now-next.captured_ms>=FreshMs || next.captured_ms<captured ||
        (next.session==session && next.sequence<=last_read))
      return forget(Status::Stale);
    // A newer connection invalidates this action and all previous sessions.
    // Keep the sample ordering even if its settings turn out to be malformed.
    const bool changed=session!=retired && next.session!=session;
    session=next.session;
    last_read=next.sequence;
    captured=next.captured_ms;
    if (changed || next.captured_ms<earliest) return forget(Status::Stale);
    if (!member(next.flap,Choice::Auto,Choice::Closed) ||
        !member(next.map,Choice::Map1,Choice::Map4) ||
        !member(next.sound,Choice::SoundOff,Choice::SoundOn) ||
        !member(next.burble,Choice::BurbleOff,Choice::Burble12) ||
        next.position>Position::Closed || (next.supported & 1u) ||
        next.supported>=2*bit(Choice::Burble12))
      return forget(Status::Failed);

    view=next;
    if (!view.profile) view.map=view.burble=Choice::Unknown;
    return state=safe(view) ? Status::Ready : Status::Locked;
  }
  Status capability(Choice c) const {
    if (!(view.supported & bit(c))) return Status::Unsupported;
    // A forced flap mode must always have a path back to automatic mode.
    if ((c==Choice::Open || c==Choice::Closed) && !(view.supported & bit(Choice::Auto)))
      return Status::Unsupported;
    if ((c>=Choice::Map1 && c<=Choice::Map4) || c>=Choice::BurbleOff) {
      if (!(view.supported & bit(view.map))) return Status::Missing;
    }
    return Status::Ready;
  }
  Choice reported() const {
    if (target<=Choice::Closed) return view.flap;
    if (target<=Choice::Map4) return view.map;
    if (target<=Choice::SoundOn) return view.sound;
    return view.burble;
  }
};

} // namespace controls
} // namespace f15
