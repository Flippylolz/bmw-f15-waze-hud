// Real monotonic, host-only watchdog. Python starts isolated copies of this
// fixture. One consumer owns the paired SDK and its own display copy. Source
// processes supply synthetic observations through anonymous pipes only.
#include "f15_card.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {
#define CHECK(condition) do { if (!(condition)) throw __LINE__; } while (0)
enum Case {
    Silence, LostVisible, LostQueued, Reconnect, FactoryVisible, FactoryQueued,
    WarningVisible, WarningQueued, ReservedSilence, Recovery, Cases
};
static f15_owner owner;
static uint8_t screen[F15_READ_BYTES];
static f15_owner_ticket late;
static uint64_t expiryLag, lossLag, priorityLag;
static uint64_t earlyLag, remaining, residual;
static unsigned heartbeats, blankChecks;

static uint64_t micros() {
    timespec ts{};
    CHECK(clock_gettime(CLOCK_MONOTONIC,&ts)==0);
    return uint64_t(ts.tv_sec)*1000000+ts.tv_nsec/1000;
}
static uint64_t now() { return micros()/1000; }

static int descriptor(const char *text) {
    char *end=nullptr;
    long n=std::strtol(text,&end,10);
    struct stat s{};
    CHECK(*text && !*end && n>=3 && n<=INT_MAX);
    CHECK(!fstat(int(n),&s) && S_ISFIFO(s.st_mode));
    return int(n);
}

// Records are local to identical test binaries, never a transport format.
// A request is only a sampling trigger. Timestamp the observation at source.
static int produce(int scenario) {
    CHECK(scenario>=0 && scenario<Cases);
    const uint64_t id=1+scenario;
    char request;
    for (unsigned i=0;i<2;++i) {
        CHECK(read(STDIN_FILENO,&request,1)==1 && request=='+');
        const auto at=now();
        f15_maneuver_sample f={{id,id,at,at,1,1,F15_MANEUVER_AVAILABLE},at,1,
            F15_MANEUVER_UTURN_LEFT,120};
        if (scenario==Recovery) {
            f.direction=F15_MANEUVER_UTURN_RIGHT;
            f.distance_m=80;
        }
        static_assert(sizeof f<=PIPE_BUF,"Test report must be atomic");
        CHECK(write(STDOUT_FILENO,&f,sizeof f)==ssize_t(sizeof f));
    }
    // No further output or heartbeats are possible. Closing the control
    // pipe releases this child. Two cases die without a terminal report.
    CHECK(read(STDIN_FILENO,&request,1)==0);
    if (scenario==LostVisible || scenario==LostQueued) _exit(17);
    return 0;
}

// Return true on an arriving record or EOF. Recompute the wait on EINTR or
// a premature wake. No progress from a source is needed for timer service.
static bool ready(int input,uint64_t until) {
    for (;;) {
        const auto t=now();
        pollfd fd{input,POLLIN,0};
        const int n=poll(&fd,1,until>t ? int(until-t) : 0);
        if (n<0 && errno==EINTR) continue;
        CHECK(n>=0 && !(fd.revents & (POLLERR|POLLNVAL)));
        if (n) return true;
        if (now()>=until) return false;
    }
}

static f15_display_status current(uint64_t id,uint64_t t,unsigned priority=F15_MANEUVER_AVAILABLE) {
    return {{id,id,t,t,1,1,priority},7,1};
}

static void checkView(bool right) {
    // Validate the downward tip's shoulder and count the separated digit
    // groups. Recovery must replace the 120 m left cue with an 80 m right.
    const auto *row=screen+4*F15_READ_WIDTH*90;
    CHECK(row[4*(right?95:84)]==255 && !row[4*(right?84:95)]);
    int groups=0;
    bool previous=false;
    for (int x=148;x<279;++x) {
        bool ink=false;
        for (int y=20;y<87;++y)
            if (screen[4*(F15_READ_WIDTH*y+x)]) ink=true;
        if (ink && !previous) ++groups;
        previous=ink;
    }
    CHECK(groups==(right?2:3));
}

// The drawing belongs to this consumer, independent of both SDK buffers.
// Measure withdrawal after the local copy is actually blanked.
static uint64_t eraseLocal() {
    std::memset(screen,0,sizeof screen);
    const auto at=micros();
    for (auto v:screen) CHECK(!v);
    return at;
}

static uint64_t cleared(const f15_provider_result& r,unsigned expected) {
    CHECK(r.display.event==expected && r.display.clear && !r.display.bgra);
    CHECK(!r.display.expires_ms && !r.wake_ms && !r.output && !r.length);
    return eraseLocal();
}

static void earlyWithdrawal(int input,uint64_t id,uint64_t due,f15_owner_ticket ticket,
                            const f15_provider_result& view) {
    constexpr uint32_t allowance=50; // Experimental Mac scheduling allowance only.
    CHECK(!view.display.clear && view.display.expires_ms==due);
    const auto retire=f15_display_retire_at(&view,now(),allowance);
    CHECK(retire==due-allowance);
    std::memcpy(screen,view.display.bgra,sizeof screen);
    // The local copy stays private until the final deadline check.
    const auto publish=f15_display_retire_at(&view,now(),allowance);
    if (!publish) eraseLocal();
    CHECK(publish==retire);
    checkView(false);

    // No intervening SDK operation. The original delivery can be checked
    // once more after erasure, but must never qualify for presentation.
    CHECK(!ready(input,retire));
    const auto blank=eraseLocal();
    earlyLag=blank-retire*1000;
    remaining=blank<due*1000 ? due*1000-blank : 0;
    residual=blank>due*1000 ? blank-due*1000 : 0;
    CHECK(!f15_display_retire_at(&view,now(),allowance));
    for (;;) {
        const auto t=now();
        const auto status=current(id,t);
        const auto r=f15_owner_tick(&owner,t,&status);
        CHECK(!f15_display_retire_at(&r,t,allowance));
        for (auto v:screen) CHECK(!v);
        if (t>=due) {
            cleared(r,F15_READ_EXPIRED);
            cleared(f15_owner_take(&owner,t,&status,ticket),F15_READ_REVOKED);
            return;
        }
        CHECK(!r.display.bgra && !r.display.clear && r.display.event==F15_READ_NONE);
        CHECK(r.wake_ms==due && r.display.expires_ms==due);
        ++blankChecks;
        CHECK(!ready(input,std::min(due,t+10)));
    }
}

static void exercise(int scenario,int input,int control) {
    const uint64_t id=1+scenario;
    CHECK(f15_owner_open(&owner,now(),id,id,7));
    f15_owner_ticket ticket{};
    uint64_t due=0;
    for (int i=0;i<2;++i) {
        CHECK(write(control,"+",1)==1 && ready(input,now()+2000));
        f15_maneuver_sample f{};
        CHECK(read(input,&f,sizeof f)==ssize_t(sizeof f));
        CHECK(f.distance_m==(scenario==Recovery?80u:120u));
        CHECK(f.direction==(scenario==Recovery?F15_MANEUVER_UTURN_RIGHT:F15_MANEUVER_UTURN_LEFT));
        const auto t=now();
        const auto status=current(id,t);
        auto r=f15_owner_push(&owner,t,&f,&status,&ticket);
        due=r.wake_ms;
        CHECK(!r.display.bgra && !r.display.expires_ms && due==f.status.route_ms+F15_RX_MAX_AGE_MS);
        CHECK(r.display.event==(i?F15_READ_NONE:F15_READ_CLEAR) && bool(r.display.clear)==!i);
        CHECK(bool(ticket.session)==bool(i));
        if (r.display.clear) std::memset(screen,0,sizeof screen);
        for (auto v:screen) CHECK(!v);
        // Ensure strictly new evidence even on a lightly loaded host.
        CHECK(!ready(input,t+3));
    }

    auto t=now();
    auto status=current(id,t);
    CHECK(t<due);
    if (scenario==Reconnect) {
        CHECK(late.session && late.session!=ticket.session);
        CHECK(late.display.destination==ticket.display.destination);
        cleared(f15_owner_take(&owner,t,&status,late),F15_READ_REVOKED);
        cleared(f15_owner_take(&owner,t,&status,ticket),F15_READ_CLOSED);
    } else if (scenario==ReservedSilence) {
        earlyWithdrawal(input,id,due,ticket,f15_owner_take(&owner,t,&status,ticket));
    } else {
        const bool queued=scenario==LostQueued || scenario==FactoryQueued || scenario==WarningQueued;
        if (!queued) {
            const auto view=f15_owner_take(&owner,t,&status,ticket);
            CHECK(view.display.event==F15_READ_BITMAP && view.display.bgra && !view.display.clear);
            CHECK(view.wake_ms==due && view.display.expires_ms==due && now()<due);
            std::memcpy(screen,view.display.bgra,sizeof screen);
            checkView(scenario==Recovery);
            CHECK(now()<due);
        }
        if (scenario==Silence) {
            for (;;) {
                CHECK(!ready(input,std::min(due,now()+100)));
                t=now();
                status=current(id,t);
                const auto r=f15_owner_tick(&owner,t,&status);
                if (t>=due) {
                    expiryLag=cleared(r,F15_READ_EXPIRED)-due*1000;
                    break;
                }
                CHECK(!r.display.bgra && !r.display.clear && r.display.event==F15_READ_NONE);
                CHECK(r.wake_ms==due && r.display.expires_ms==due);
                checkView(false);
                ++heartbeats;
            }
            cleared(f15_owner_take(&owner,t,&status,ticket),F15_READ_REVOKED);
        } else if (scenario==LostVisible || scenario==LostQueued) {
            if (queued) late=ticket;
            const auto start=micros();
            CHECK(!close(control) && ready(input,due));
            char byte;
            CHECK(read(input,&byte,1)==0);
            const auto blank=cleared(f15_owner_stop(&owner,F15_READ_EOF),F15_READ_EOF);
            CHECK(blank/1000<due);
            lossLag=std::max(lossLag,blank-start);
            cleared(f15_owner_take(&owner,now(),&status,ticket),F15_READ_CLOSED);
            CHECK(!close(input));
            return;
        } else if (scenario==Recovery) {
            cleared(f15_owner_stop(&owner,F15_READ_END),F15_READ_END);
        } else {
            // Independent priority event while the producer cannot reply.
            const auto scheduled=now()+25;
            CHECK(!ready(input,scheduled));
            t=now();
            const bool bmw=scenario==FactoryVisible || scenario==FactoryQueued;
            status=current(id,t,bmw?F15_MANEUVER_BMW:F15_MANEUVER_WARNING);
            const auto blank=cleared(f15_owner_tick(&owner,t,&status),
                                     bmw?F15_READ_FACTORY:F15_READ_YIELD);
            CHECK(blank/1000<due);
            priorityLag=std::max(priorityLag,blank-scheduled*1000);
            cleared(f15_owner_take(&owner,now(),&status,ticket),F15_READ_CLOSED);
        }
    }
    CHECK(!ready(input,0)); // still silent and still holding its end open
    CHECK(!close(control) && !close(input));
}
} // namespace

int main(int argc,char **argv) {
    try {
        if (argc==3 && !std::strcmp(argv[1],"--producer") && std::strlen(argv[2])==1)
            return produce(argv[2][0]-'0');
        CHECK(argc==1+2*Cases);
        for (int i=0;i<Cases;++i)
            exercise(i,descriptor(argv[1+2*i]),descriptor(argv[2+2*i]));
        std::printf("Owner watchdog passed. %d sources, %u silent heartbeats. "
                    "Expiry scheduling lag %llu us, maximum release to EOF clear %llu us, "
                    "maximum scheduled priority to clear %llu us.\n",Cases,heartbeats,
                    (unsigned long long)expiryLag,(unsigned long long)lossLag,
                    (unsigned long long)priorityLag);
        std::printf("Experimental 50 ms reserve. Local wake lag %llu us, "
                    "remaining margin %llu us, residual lateness %llu us, %u blank checks.\n",
                    (unsigned long long)earlyLag,(unsigned long long)remaining,
                    (unsigned long long)residual,blankChecks);
        return 0;
    } catch (int line) {
        std::fprintf(stderr,"Owner watchdog check failed at line %d.\n",line);
        return 1;
    }
}
