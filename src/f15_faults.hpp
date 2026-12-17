// Portable engine-fault workflow. The host supplies an approved provider.
// No address, diagnostic service, vehicle command or file I/O lives here.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace f15 { namespace faults {
constexpr unsigned Capacity = 32;
enum class Kind { Stored, Pending, Permanent, Unknown };
enum class Read { Complete, Partial, Unsupported, Unavailable, Failed };
enum class State {
  Idle, Ready, Empty, Partial, Unsupported, Unavailable, Failed, Ineligible,
  Unsafe, RepairRequired, ArchiveFailed, Confirm, Cancelled, Stale,
  ClearFailed, Unverified, Remaining, Verified
};

struct Entry {
  char code[7] = {};                // BMW six hex digits, or five-character OBD
  Kind kind = Kind::Unknown;
  char description[128] = {};       // optional, plain UTF-8
  unsigned status = 0;              // optional provider status byte
};
struct Report {
  uint64_t session = 0, revision = 0; // increasing session and per-session sample ID
  unsigned count = 0;
  Entry entries[Capacity] = {};
  bool imported = false;           // imported text is strictly read-only
};
struct Conditions {
  uint64_t session = 0;
  bool parked = false, ignition_on = false, engine_off = false, clear_supported = false;
};
struct Provider {
  void* context = nullptr;
  Read (*read)(void*, Report&) = nullptr;
  bool (*conditions)(void*, Conditions&) = nullptr;
  bool (*archive)(void*, const Report&) = nullptr;
  bool (*clear_eligible)(void*, const Report&) = nullptr;
};

inline const char* text(Kind k) {
  const char* const names[] = {"Stored", "Pending", "Permanent", "Unknown"};
  return unsigned(k)<4 ? names[unsigned(k)] : "Unknown";
}
inline const char* text(const Entry& e) {
  if (e.kind==Kind::Permanent) return text(e.kind);
  // Match iDriveDeck's display priority. Retain the underlying status byte.
  if (e.status&1) return "Active";
  if (e.status&4) return "Pending";
  if (e.status&8) return "Stored";
  return text(e.kind);
}
inline const char* text(Read r) {
  const char* const names[] = {"Complete", "Partial", "Unsupported", "Unavailable", "Failed"};
  return unsigned(r)<5 ? names[unsigned(r)] : "Invalid report";
}
inline const char* text(State s) {
  const char* const names[] = {
    "Read engine codes", "Engine codes found", "No engine codes reported",
    "Partial report", "Not supported", "No reply", "Invalid report",
    "No eligible clear", "Park with ignition on and engine off", "Confirm repair first",
    "Archive unavailable", "Clear eligible engine codes?", "Cancelled",
    "Report changed. Read again", "Clear not confirmed", "Readback inconclusive",
    "Engine codes remain", "No engine codes on reread"
  };
  return unsigned(s)<sizeof names/sizeof names[0] ? names[unsigned(s)] : "Unknown";
}

namespace detail {
inline int hex(char v) {
  if (v>='0' && v<='9') return v-'0';
  if (v>='A' && v<='F') return v-'A'+10;
  return -1;
}

inline bool valid_code(const char* s) {
  unsigned start=0, end=6;
  if (s[5]==0) {
    if (s[0]!='P' && s[0]!='U' && s[0]!='B' && s[0]!='C') return false;
    if (s[1]<'0' || s[1]>'3') return false;
    start=1;
    end=5;
  }
  if (s[end]) return false;
  unsigned nonzero=0;
  for (unsigned i=start;i<end;i++) {
    int digit=hex(s[i]);
    if (digit<0) return false;
    nonzero|=unsigned(digit);
  }
  return nonzero!=0;
}

// Bound every provider string before comparing or handing it to a display.
// Reject malformed UTF-8, control bytes and line or direction overrides.
inline bool label(const char* s) {
  size_t i=0;
  while (i<sizeof(Entry::description)) {
    unsigned cp=(unsigned char)s[i++];
    if (!cp) return true;
    if (cp<32 || cp==127) return false;
    if (cp<128) continue;
    if (cp<0xc2 || cp>0xf4) return false;
    const unsigned extra=cp<0xe0 ? 1 : (cp<0xf0 ? 2 : 3);
    const unsigned min=extra==1 ? 0x80 : (extra==2 ? 0x800 : 0x10000);
    cp&=0x7f>>(extra+1);
    if (i+extra>=sizeof(Entry::description)) return false;
    for (unsigned j=0;j<extra;j++) {
      const unsigned tail=(unsigned char)s[i++];
      if ((tail&0xc0)!=0x80) return false;
      cp=(cp<<6)|(tail&0x3f);
    }
    if (cp<min || cp<0xa0 || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) ||
        (cp>=0x2028 && cp<=0x202e) || (cp>=0x2066 && cp<=0x2069)) return false;
  }
  return false;
}

inline bool equal(const char* a, const char* b) {
  while (*a && *a==*b) { ++a; ++b; }
  return *a==*b;
}

inline bool valid(const Report& r) {
  if (!r.session || !r.revision || r.count>Capacity) return false;
  for (unsigned i=0;i<r.count;i++) {
    const Entry& e=r.entries[i];
    if (!valid_code(e.code) || !label(e.description) || e.status>255 ||
        unsigned(e.kind)>unsigned(Kind::Unknown)) return false;
    for (unsigned j=0;j<i;j++)
      if (r.entries[j].kind==e.kind && equal(r.entries[j].code,e.code)) return false;
  }
  return true;
}

// Any difference invalidates the operator's previous review, including a
// changed order, a newly limited scope or a switch to an imported source.
inline bool same(const Report& a, const Report& b) {
  if (a.count!=b.count || b.imported) return false;
  for (unsigned i=0;i<a.count;i++) {
    const Entry& x=a.entries[i];
    const Entry& y=b.entries[i];
    if (x.kind!=y.kind || x.status!=y.status || !equal(x.code,y.code) ||
        !equal(x.description,y.description)) return false;
  }
  return true;
}

// Read only the text emitted by iDriveDeck's engine-code report. A captured
// report cannot establish eligibility, physical state or a fresh session.
struct DeckText {
  const char* pos;
  size_t left;
  bool take(const char* literal) {
    size_t i=0;
    while (literal[i]) {
      if (i==left || literal[i]!=pos[i]) return false;
      ++i;
    }
    pos+=i;
    left-=i;
    return true;
  }
  bool end() { return !left || take("\n") || take("\r\n"); }
  bool count(unsigned& n) {
    unsigned digits=0;
    while (left && *pos>='0' && *pos<='9') {
      if (digits==6 || (digits && !n)) return false;
      n=n*10+unsigned(*pos-'0');
      digits++;
      ++pos;
      --left;
    }
    return digits!=0;
  }
  bool row(Entry& e) {
    if (left<17) return false;
    for (unsigned i=0;i<6;i++) e.code[i]=pos[i];
    pos+=6;
    left-=6;
    // Export rows are six digits. Do not treat an embedded NUL as a
    // five-character OBD code, which is valid only on the typed interface.
    if (!e.code[5] || !valid_code(e.code) || !take("  status ")) return false;
    int a=hex(pos[0]), b=hex(pos[1]);
    if (a<0 || b<0) return false;
    e.status=unsigned(16*a+b);
    if (e.status&4) e.kind=Kind::Pending;
    else if (e.status&8) e.kind=Kind::Stored;
    pos+=2;
    left-=2;
    // The exporting worker omits every row with an empty status mask.
    return e.status && end();
  }
  Read parse(Report& out) {
    unsigned expected=0, seen=0;
    if (!take("Engine: ") || !count(expected) || !take(expected==1 ? " code" : " codes"))
      return Read::Failed;
    bool limited=take(" (pending/confirmed only)");
    if (!end()) return Read::Failed;
    while (left && *pos!='M') {
      Entry e{};
      if (seen>=expected || seen>=128 || !row(e)) return Read::Failed;
      if (seen<Capacity) {
        for (unsigned i=0;i<seen;i++)
          if (equal(e.code,out.entries[i].code)) return Read::Failed;
        out.entries[out.count++]=e;
      }
      ++seen;
    }
    if (take("More codes returned; first 128 shown")) {
      if (seen!=128 || expected<=128 || !end()) return Read::Failed;
    }
    if (take("More codes may exist")) {
      if (!end()) return Read::Failed;
      limited=true;
    }
    if (left) return Read::Failed;
    return limited || out.count!=expected ? Read::Partial : Read::Complete;
  }
};
}  // namespace detail

inline Read decode_deck(const char* bytes, size_t length, Report& result) {
  result=Report{};
  result.imported=true;
  if (!bytes || !length || length>8192) return Read::Failed;
  detail::DeckText input{bytes,length};
  Read q=input.parse(result);
  if (q==Read::Failed) {
    result=Report{};
    result.imported=true;
  }
  return q;
}

// One owner per controller and a serial, synchronous provider. The host
// invalidates pending requests on view exit, timeout and connection changes.
class Controller {
 public:
  explicit Controller(const Provider& host) : source(host) {}
  Controller(const Controller&)=delete;
  Controller& operator=(const Controller&)=delete;

  State state() const { return view; }
  Read quality() const { return quality_; }
  const Report& report() const { return current; }
  uint64_t ticket() const { return armed; }

  // Report-level eligibility only. The provider must still authorise the
  // operation using current conditions at both prepare and confirm.
  bool eligible() const {
    if (!reviewable() || current.imported) return false;
    bool any=false;
    for (unsigned i=0;i<current.count;i++) {
      const auto k=current.entries[i].kind;
      if (k==Kind::Unknown) return false;
      if (k!=Kind::Permanent) any=true;
    }
    return any;
  }

  State reset() {
    if (busy) return State::Unavailable;
    // Retain the sample high-water mark and ticket sequence to reject replays.
    armed=0;
    current=Report{};
    quality_=Read::Unavailable;
    return view=State::Idle;
  }

  State read() {
    if (busy) return State::Unavailable;
    Lock lock(busy);
    armed=0;
    return view=sample();
  }

  State prepare(bool repaired) {
    if (busy) return State::Unavailable;
    Lock lock(busy);
    if (!reviewable()) return view;
    if (!eligible()) return view=State::Ineligible;
    if (!repaired) {
      armed=0;
      return view=State::RepairRequired;
    }
    if (view==State::Confirm) return view;
    const auto allowed=preflight();
    if (allowed!=State::Ready) return view=allowed;
    // The host must attest durable preservation of the actual evidence,
    // including any separate diagnostic context or freeze-frame data.
    if (!source.archive || !source.archive(source.context,current))
      return view=State::ArchiveFailed;
    armed=++sequence;
    return view=State::Confirm;
  }

  State cancel() {
    if (busy) return State::Unavailable;
    if (armed) {
      armed=0;
      view=State::Cancelled;
    }
    return view;
  }

  State confirm(uint64_t id) {
    if (busy) return State::Unavailable;
    Lock lock(busy);
    const uint64_t expected=armed;
    armed=0; // consume even invalid confirmations before entering provider code
    if (!id || id!=expected) return view=State::Stale;

    const Report reviewed=current;
    if (sample(reviewed.session)!=State::Ready || !detail::same(reviewed,current))
      return view=State::Stale;
    const auto allowed=preflight();
    if (allowed!=State::Ready) return view=allowed;

    // The provider must check its own session, revision and permissions at
    // the point of use. There is exactly one request and no retry path.
    const bool acknowledged=source.clear_eligible(source.context,current);
    const auto after=sample(reviewed.session);
    if (!acknowledged) return view=State::ClearFailed;
    if (quality_!=Read::Complete || current.imported)
      return view=State::Unverified;
    if (after!=State::Empty) return view=State::Remaining;
    // A normal clear cannot attest removal of a permanent DTC.
    for (unsigned i=0;i<reviewed.count;i++)
      if (reviewed.entries[i].kind==Kind::Permanent) return view=State::Unverified;
    return view=State::Verified;
  }

 private:
  const Provider source;
  Report current{};
  Read quality_=Read::Unavailable;
  State view=State::Idle;
  uint64_t session=0, revision=0, armed=0, sequence=0;
  bool busy=false;
  struct Lock {
    bool& flag;
    explicit Lock(bool& b) : flag(b) { flag=true; }
    ~Lock() { flag=false; }
  };

  bool reviewable() const {
    return view==State::Ready || view==State::RepairRequired ||
           view==State::Cancelled || view==State::Confirm;
  }
  State sample(uint64_t expected=0) {
    // Don't expose the provider's raw buffer before validation.
    Report candidate{};
    quality_=source.read ? source.read(source.context,candidate) : Read::Unsupported;
    current=Report{};
    if (quality_!=Read::Complete && quality_!=Read::Partial) {
      if (quality_==Read::Unsupported) return State::Unsupported;
      if (quality_==Read::Unavailable) return State::Unavailable;
      quality_=Read::Failed;
      return State::Failed;
    }
    if (!detail::valid(candidate)) {
      quality_=Read::Failed;
      return State::Failed;
    }
    if ((expected && expected!=candidate.session) || candidate.session<session ||
        (session==candidate.session && candidate.revision<=revision)) {
      quality_=Read::Failed;
      return State::Stale;
    }
    current=candidate;
    session=current.session;
    revision=current.revision;
    if (quality_==Read::Partial) return State::Partial;
    return current.count ? State::Ready : State::Empty;
  }

  State preflight() {
    if (!source.conditions || !source.clear_eligible) return State::Unsupported;
    Conditions live{};
    if (!source.conditions(source.context,live)) return State::Unavailable;
    if (live.session!=current.session) {
      current=Report{};
      quality_=Read::Failed;
      return State::Stale;
    }
    if (!live.clear_supported) return State::Unsupported;
    if (!live.parked || !live.ignition_on || !live.engine_off) return State::Unsafe;
    return State::Ready;
  }
};
}}  // namespace f15::faults
