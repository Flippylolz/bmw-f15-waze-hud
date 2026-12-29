// Installed synthetic smoke test. The supervisor owns both private pipes.
// No frame source, screen, application data or diagnostic output.
#define _POSIX_C_SOURCE 200809L
#include "banner_fixture.hpp"
#include "f15_card_stream.h"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

namespace {
// Match the fixed, non-sensitive failure categories in bench_check.py.
enum { Closed=10, Handshake, Timer, Pipe, Expiry, Pixels, Protocol,
       Dropped=17, WrongDeadline=19, LateCheck=20, Visibility=21 };
constexpr uint64_t session=(uint64_t(1)<<43)+17;
f15_read_state reader;
uint64_t limit,visible_until;

void check(bool ok,int code) {
    if(ok) return;
    visible_until=0;
    f15_read_stop(&reader,code==Closed ? F15_READ_EOF : F15_READ_IO_ERROR);
    std::exit(code);
}

uint64_t now_ms() {
    timespec t;
    check(clock_gettime(CLOCK_MONOTONIC,&t)==0,Timer);
    return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_nsec)/1000000;
}

bool retry() { return errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK; }

void ready(int fd,short events,uint64_t deadline) {
    if(visible_until) deadline=std::min(deadline,visible_until);
    deadline=std::min(deadline,limit);
    for(;;) {
        pollfd p={fd,events,0};
        const uint64_t now=now_ms();
        check(now<deadline,deadline==limit ? Timer : Expiry);
        const int n=poll(&p,1,int(deadline-now));
        if(!n || (n<0 && errno==EINTR)) continue;
        check(n>0 && (p.revents & (events|POLLHUP)),Pipe);
        return;
    }
}

size_t receive(uint8_t *bytes,size_t size,uint64_t deadline) {
    for(;;) {
        ready(STDIN_FILENO,POLLIN,deadline);
        const ssize_t n=read(STDIN_FILENO,bytes,size);
        if(n<0 && retry()) continue;
        check(n>0,n==0 ? Closed : Pipe);
        return size_t(n);
    }
}

void announce() {
    const char message[]="listening banner 1\n";
    uint8_t bytes[sizeof(message)-1];
    for(size_t used=0;used<sizeof(bytes);)
        used+=receive(bytes+used,sizeof(bytes)-used,limit);
    check(!std::memcmp(bytes,message,sizeof(bytes)),Handshake);
    check(f15_read_banner_open(&reader)==1,Handshake);
}

void send_bytes(const uint8_t *p,size_t size,uint64_t oldest) {
    while(size) {
        ready(STDOUT_FILENO,POLLOUT,oldest ? oldest+F15_RX_MAX_AGE_MS : limit);
        const uint64_t now=now_ms();
        const auto idle=f15_read_next(&reader,now,nullptr,0);
        check(idle.event!=F15_READ_EXPIRED,Expiry);
        check(idle.event==F15_READ_NONE && !idle.clear && idle.expires_ms==visible_until,Visibility);
        check(!oldest || f15_rx_fresh(now,oldest),Expiry);
        const ssize_t n=write(STDOUT_FILENO,p,std::min<size_t>(size,65536));
        if(n<0 && retry()) continue;
        check(n>0,Pipe);
        p+=n;
        size-=size_t(n);
    }
}

void verify_pixels(const uint8_t *image,bool right) {
    // FNV-1a regression values for the independent 100 m reference image
    // and its left turn, mirroring only the 100 x 100 arrow box.
    uint32_t hash=2166136261u;
    for(size_t i=0;i<F15_READ_BYTES;++i) hash=(hash^image[i])*16777619u;
    check(hash==(right ? 0xc03faaacu : 0xa90d232cu),Pixels);
}

void reply(uint32_t expected,uint64_t deadline,bool right=false) {
    // One outstanding request. A second event in the same read is unexpected.
    static uint8_t bytes[65536];
    for(;;) {
        const size_t n=receive(bytes,sizeof(bytes),deadline);
        const auto r=f15_read_next(&reader,now_ms(),bytes,n);
        if(r.clear) visible_until=0;
        check(r.consumed==n,Protocol);
        check(r.event!=F15_READ_DROPPED,Dropped);
        check(r.event!=F15_READ_EXPIRED || expected==F15_READ_EXPIRED,Expiry);
        if(r.event==F15_READ_NONE) {
            check(!r.clear && r.expires_ms==visible_until && bool(r.bgra)==bool(visible_until),Visibility);
            continue;
        }
        check(r.event==expected,Protocol);
        if(expected==F15_READ_BITMAP) {
            check(!r.clear && r.bgra,Visibility);
            check(r.expires_ms==deadline,WrongDeadline);
            verify_pixels(r.bgra,right);
            check(now_ms()<deadline,LateCheck);
            visible_until=deadline;
        } else {
            check(r.clear && !r.bgra && !r.expires_ms,Visibility);
        }
        return;
    }
}

void picture(bool right,bool split,uint32_t expected,bool blank=false) {
    const uint64_t route=now_ms();
    f15card_test::Banner b(right,split);
    if(blank) std::fill(b.bytes.begin(),b.bytes.end(),0);
    // Distinct real clock ticks catch a receiver that renews freshness at
    // capture or recognition instead of using the original route observation.
    while(now_ms()==route) check(poll(nullptr,0,1)==0 || errno==EINTR,Timer);
    const f15_card_frame frame={session,route,now_ms(),1,1,1,b.width,b.height,uint32_t(b.stride)};
    f15_rx_prefix prefix;
    check(f15_card_picture(&prefix,now_ms(),&frame)==1 && prefix.size==F15_CARD_HEADER &&
          prefix.oldest_ms==route && b.size()==F15_CARD_PAYLOAD,Protocol);
    send_bytes(prefix.data,prefix.size,prefix.oldest_ms);
    send_bytes(b.data(),b.size(),prefix.oldest_ms);
    reply(expected,route+F15_RX_MAX_AGE_MS,right);
}

void pair(bool right,bool split) {
    picture(right,split,F15_READ_CLEAR);
    picture(right,split,F15_READ_BITMAP);
}

void expire() {
    // The local timer must withdraw the image without waiting for input.
    // Consume the independent receiver notification only after that check.
    check(visible_until && visible_until<limit,Expiry);
    for(;;) {
        const uint64_t now=now_ms();
        if(now>=visible_until) break;
        pollfd p={STDIN_FILENO,POLLIN,0};
        const int n=poll(&p,1,int(visible_until-now));
        if(n<0 && errno==EINTR) continue;
        check(n>=0 && (!n || now_ms()>=visible_until),Expiry);
    }
    const auto r=f15_read_next(&reader,now_ms(),nullptr,0);
    check(r.event==F15_READ_EXPIRED && r.clear && !r.bgra && !r.expires_ms,Expiry);
    visible_until=0;
    reply(F15_READ_EXPIRED,limit);
}

// A disappearing "i" changes miles to apparent metres. Both are readable
// shapes, so fail the trial if the independently selected family is ignored.
void selected_units() {
    static f15_card card;
    for (bool split : {false,true}) for (bool metric : {false,true}) for (bool uturn : {false,true}) {
        f15card_test::Banner m(true,split);
        if (uturn) m.returning(metric,split);
        auto mi=m;
        mi.miles(split);
        const uint32_t units=metric ? F15_CARD_METRIC : F15_CARD_IMPERIAL;
        check(f15_card_open_units(&card,session,units),Handshake);
        const auto &correct=metric ? m : mi;
        const auto &conflict=metric ? mi : m;
        for (uint64_t t=1;t<=5;++t) {
            const auto &b=t==3 ? conflict : correct;
            const f15_card_frame input={session,t,t,1,1,1,1440,540,5760};
            const auto result=f15_card_push(&card,t,&input,b.data(),b.size()).display;
            if (t==3) check(result.event==F15_READ_CLEAR && result.clear && !result.bgra,Visibility);
            else if (t==2 || t==5) check(result.event==F15_READ_BITMAP && result.bgra,Pixels);
            else check(result.event==F15_READ_NONE && !result.bgra,Visibility);
        }
        check(f15_card_stop(&card,F15_READ_END).display.clear,Protocol);
    }
}
// An isolated SDK check. The actual owner and monitor must provide
// their own observations independently.
void simulated_owner() {
    static f15_maneuver_session source;
    static f15_owner monitor;
    for (bool warning : {false,true}) {
        const uint64_t connection=warning ? 2 : 1;
        const uint64_t target=connection+8;
        check(f15_owner_open(&monitor,100,connection,1,target) &&
              f15_maneuver_open(&source,100,connection,1),Handshake);
        f15_maneuver_sample turn={{connection,1,110,112,1,1,F15_MANEUVER_AVAILABLE},
                                  111,1,F15_MANEUVER_UTURN_LEFT,120};
        f15_display_status owner={{connection,1,113,114,1,1,F15_MANEUVER_AVAILABLE},target,1};
        f15_owner_ticket ticket{};
        check(!f15_maneuver_push(&source,113,&turn).display.bgra,Protocol);
        auto first=f15_owner_push(&monitor,114,&turn,&owner,&ticket);
        check(first.display.clear && !ticket.display.route_ms && !first.display.bgra && first.wake_ms==1310,Protocol);
        turn.status.route_ms=210;
        turn.observed_ms=211;
        turn.status.priority_ms=212;
        auto confirmed=f15_maneuver_push(&source,213,&turn);
        check(confirmed.display.bgra && confirmed.wake_ms==1410,Pixels);
        owner.owner.route_ms=213;
        owner.owner.priority_ms=214;
        auto queued=f15_owner_push(&monitor,214,&turn,&owner,&ticket);
        check(!queued.display.bgra && queued.wake_ms==1410 && ticket.display.route_ms==210,Protocol);
        check(ticket.session==connection && ticket.generation==1 && ticket.display.destination==target,Protocol);
        owner.owner.route_ms=225;
        owner.owner.priority_ms=226;
        if (warning) owner.owner.priority=F15_MANEUVER_WARNING;
        auto take=f15_owner_take(&monitor,226,&owner,ticket);
        if (warning) {
            check(take.display.event==F15_READ_YIELD && take.display.clear && !take.display.bgra,Visibility);
        } else {
            check(take.display.bgra && take.display.bgra!=confirmed.display.bgra &&
                  !std::memcmp(take.display.bgra,confirmed.display.bgra,F15_READ_BYTES),Pixels);
            check(take.wake_ms==1410 && take.display.expires_ms==1410,WrongDeadline);
            // A sample Mac scheduling allowance never extends an SDK lease.
            check(f15_display_retire_at(&take,226,50)==1360 &&
                  !f15_display_retire_at(&take,1360,50),WrongDeadline);
            // Advance the receiver's timer without another producer call.
            owner.owner.route_ms=1408;
            owner.owner.priority_ms=1409;
            check(f15_owner_tick(&monitor,1409,&owner).wake_ms==1410,Expiry);
            auto end=f15_owner_tick(&monitor,1410,&owner);
            check(end.display.clear && end.display.event==F15_READ_EXPIRED && !end.wake_ms,Expiry);
        }
        check(f15_owner_stop(&monitor,F15_READ_END).display.clear &&
              f15_maneuver_stop(&source,F15_READ_END).display.clear,Protocol);
        check(f15_owner_take(&monitor,1411,&owner,ticket).display.event==F15_READ_CLOSED,Protocol);
    }
}
} // namespace

int main(int argc,char **) {
    check(argc==1,Protocol);
    limit=now_ms()+10000;
    check(signal(SIGPIPE,SIG_IGN)!=SIG_ERR,Pipe);
    for(int fd:{STDIN_FILENO,STDOUT_FILENO}) {
        const int flags=fcntl(fd,F_GETFL);
        check(flags>=0 && fcntl(fd,F_SETFL,flags|O_NONBLOCK)==0,Pipe);
    }
    announce();
    pair(true,false);
    pair(false,false); // same layout, changed turn
    pair(false,true);  // same turn, changed layout
    picture(false,true,F15_READ_CLEAR,true);
    pair(false,true);  // the blank discarded the old match
    expire();
    pair(false,true);  // expiry also requires two new captures
    f15_rx_prefix finish;
    check(f15_card_finish(&finish,session,F15_READ_FACTORY)==1 &&
          finish.size==F15_CARD_HEADER && !finish.oldest_ms,Protocol);
    send_bytes(finish.data,finish.size,finish.oldest_ms);
    reply(F15_READ_FACTORY,limit);

    // The receiver's startup deadline already runs when we enter main.
    // Keep CPU-only exercises off the live pipe. The parent still requires
    // both checks to pass before it can count this session as healthy.
    selected_units();
    simulated_owner();
    return 0;
}
