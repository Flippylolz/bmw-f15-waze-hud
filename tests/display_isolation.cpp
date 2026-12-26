// Private test peer. The supervisor owns the display and runs its timer.
// The SDK and this retained copy both live in a different process.
#include "f15_card.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {
#define CHECK(condition) do { if (!(condition)) throw __LINE__; } while (0)
static f15_owner owner;
static uint8_t bytes[F15_READ_BYTES];
constexpr size_t prefix=65536;
static_assert(F15_READ_BYTES==286*150*4,"Update the local test fixture");

uint64_t now() {
    timespec t{};
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return uint64_t(t.tv_sec)*1000+t.tv_nsec/1000000;
}
uint64_t advance(uint64_t previous) {
    const timespec pause={0,1000000};
    uint64_t t;
    while ((t=now())<=previous) nanosleep(&pause,nullptr);
    return t;
}
char command() {
    char c=0;
    ssize_t n;
    do n=read(STDIN_FILENO,&c,1); while (n<0 && errno==EINTR);
    CHECK(n>=0);
    return c;
}
void send(const void *src,size_t left) {
    auto p=static_cast<const uint8_t *>(src);
    while (left) {
        auto n=write(STDOUT_FILENO,p,left);
        if (n<0 && errno==EINTR) continue;
        CHECK(n>0);
        p+=n;
        left-=size_t(n);
    }
}

void prepare(bool right,unsigned reserve,uint64_t id) {
    f15_owner_ticket ticket{};
    uint64_t route=now();
    for (unsigned i=0;i<2;++i) {
        route=advance(route);
        auto turn=right ? F15_MANEUVER_UTURN_RIGHT : F15_MANEUVER_UTURN_LEFT;
        f15_maneuver_sample f={{id,id,route,route,1,1,F15_MANEUVER_AVAILABLE},
                               route,1,unsigned(turn),right ? 80u : 120u};
        f15_display_status d={{id,id,route,route,1,1,F15_MANEUVER_AVAILABLE},id,1};
        auto r=f15_owner_push(&owner,route,&f,&d,&ticket);
        CHECK(!r.display.bgra && r.wake_ms==route+F15_RX_MAX_AGE_MS);
        CHECK(r.display.event==(i ? F15_READ_NONE : F15_READ_CLEAR));
        CHECK(bool(ticket.session)==bool(i));
    }
    const auto at=advance(route);
    f15_display_status d={{id,id,at,at,1,1,F15_MANEUVER_AVAILABLE},id,1};
    auto r=f15_owner_take(&owner,at,&d,ticket);
    CHECK(r.display.event==F15_READ_BITMAP && r.display.bgra && !r.display.clear);
    const auto due=route+F15_RX_MAX_AGE_MS;
    CHECK(r.display.expires_ms==due && r.wake_ms==due);
    if (reserve) CHECK(f15_display_retire_at(&r,now(),reserve)==due-reserve);
    std::memcpy(bytes,r.display.bgra,sizeof bytes);
    if (reserve) CHECK(f15_display_retire_at(&r,now(),reserve)==due-reserve);
    else CHECK(now()<due); // Unreserved measurement control.
    // These words and copied pixels are private to the local test.
    // No SDK pointer, ticket or caller-supplied data crosses the pipe.
    const uint64_t times[]={route,due,due-reserve};
    send(times,sizeof times);
}
}

int main() {
    try {
        struct stat st{};
        CHECK(!fstat(STDIN_FILENO,&st) && S_ISFIFO(st.st_mode));
        CHECK(!fstat(STDOUT_FILENO,&st) && S_ISFIFO(st.st_mode));
        const auto mode=command();
        CHECK(mode=='L' || mode=='R' || mode=='U');
        const unsigned id=mode=='R' ? 2 : 1;
        CHECK(f15_owner_open(&owner,now(),id,id,id));
        send("O",1);
        // Waiting for a command stalls all owner operations, including tick.
        // Test-only delayed completions use the original frozen drawing.
        bool prepared=false;
        while (const char cmd=command()) {
            if (cmd=='X') _exit(17); // no stop event or last callback
            if (cmd=='S') {
                auto r=f15_owner_stop(&owner,F15_READ_END);
                CHECK(r.display.event==F15_READ_END && r.display.clear && !r.wake_ms);
                std::memset(bytes,0,sizeof bytes);
                send("S",1);
                return 0;
            }
            if (cmd=='P' || cmd=='F') {
                CHECK(!prepared);
                prepare(mode=='R',mode=='U' ? 0 : 50,id);
                prepared=true;
                send(bytes,cmd=='F' ? prefix : sizeof bytes);
            } else {
                CHECK(prepared && (cmd=='C' || cmd=='D' || cmd=='B'));
                if (cmd=='D') send(bytes+prefix,sizeof bytes-prefix);
                if (cmd=='B') send(bytes,sizeof bytes);
                send("+",1);
            }
        }
        return 0;
    } catch (int line) {
        std::fprintf(stderr,"Display isolation peer failed at line %d.\n",line);
        return 1;
    }
}
