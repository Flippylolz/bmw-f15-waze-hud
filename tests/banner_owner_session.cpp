// Synthetic source for one real --banner receiver. stdin and stdout are
// anonymous pipes. The Python harness owns the child and reference images.
#define _POSIX_C_SOURCE 200809L
#include "banner_fixture.hpp"
#include "f15_banner_provider.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

namespace {
constexpr uint64_t session=UINT64_C(0x64656d6f524f5554); // "demoROUT" checked by incident()
f15_banner_provider owner;
f15_provider_result last;
uint64_t stop_at, visible, expected_deadline;
uint8_t reference[2][F15_READ_BYTES];
bool right, visible_right;

uint64_t now() {
    timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_nsec)/1000000;
}

void apply(f15_provider_result r,uint32_t expected=F15_READ_NONE,bool withdrawing=false) {
    const auto& d=r.display;
    assert(d.event==expected && bool(d.clear)==(withdrawing || expected>=F15_READ_CLEAR));
    if(d.clear) visible=0;
    if(expected==F15_READ_BITMAP) {
        assert(d.bgra && d.expires_ms==expected_deadline);
        visible=d.expires_ms;
        visible_right=right;
    }
    assert(d.expires_ms==visible && bool(d.bgra)==bool(visible));
    // Partial reads must never expose an in-progress replacement.
    if(visible && d.consumed) assert(!std::memcmp(d.bgra,reference[visible_right],F15_READ_BYTES));
    assert(!visible || visible>now());
    assert(bool(r.length)==bool(r.output));
    assert(r.wake_ms==f15_banner_provider_deadline(&owner));
    assert(bool(r.wake_ms)==!f15_read_terminal(expected));
    last=r;
}

bool retry() { return errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK; }

void wait_for(int fd,short events) {
    for(;;) {
        const auto limit=std::min(stop_at,last.wake_ms), t=now();
        assert(t<limit);
        pollfd p={fd,events,0};
        const int n=poll(&p,1,int(limit-t));
        if(!n || (n<0 && errno==EINTR)) continue;
        assert(n>0 && (p.revents&(events|POLLHUP)));
        return;
    }
}

void send_bytes(size_t count) {
    size_t sent=0;
    while(sent<count) {
        wait_for(STDOUT_FILENO,POLLOUT);
        apply(f15_banner_provider_read(&owner,now(),nullptr,0));
        assert(!f15_banner_provider_ready(&owner) && last.length>=count-sent);
        const size_t chunk=std::min<size_t>(count-sent,sent<F15_CARD_HEADER ? 7 : 32749);
        const ssize_t n=write(STDOUT_FILENO,last.output,chunk);
        if(n<0 && retry()) continue;
        assert(n>0);
        sent+=size_t(n);
        apply(f15_banner_provider_sent(&owner,now(),size_t(n)));
    }
    assert(!f15_banner_provider_ready(&owner)); // writes never acknowledge a frame
}

void receive(uint32_t expected,size_t partial=0) {
    uint8_t bytes[16381];
    size_t total=0;
    while(!partial || total<partial) {
        wait_for(STDIN_FILENO,POLLIN);
        // Split every reply prefix and its deadline, then read larger chunks.
        const auto cap=partial ? partial-total : sizeof bytes;
        const ssize_t n=read(STDIN_FILENO,bytes,total<20 ? 1 : std::min(cap,sizeof bytes));
        if(n<0 && retry()) continue;
        assert(n>0);
        size_t used=0;
        while(used<size_t(n)) {
            const auto r=f15_banner_provider_read(&owner,now(),bytes+used,size_t(n)-used);
            assert(r.display.consumed && r.display.consumed<=size_t(n)-used);
            used+=r.display.consumed;
            if(r.display.event!=F15_READ_NONE) {
                assert(!partial && used==size_t(n));
                apply(r,expected);
                return;
            }
            apply(r);
            assert(!f15_banner_provider_ready(&owner));
        }
        total+=size_t(n);
    }
    assert(expected==F15_READ_NONE);
}

void pause_until(uint64_t deadline) {
    assert(deadline<stop_at);
    for(;;) {
        const auto t=now();
        if(t>=deadline) return;
        assert(poll(nullptr,0,int(deadline-t))==0 || errno==EINTR);
    }
}

void queue_picture(bool turn,bool dashboard,bool blank=false,uint64_t observation=0) {
    assert(f15_banner_provider_ready(&owner));
    const auto start=now(), route=observation ? observation : start;
    f15card_test::Banner source(turn,dashboard,37);
    if(blank) std::fill(source.bytes.begin(),source.bytes.end(),0);
    pause_until(start+1); // Distinguish the route observation from its capture.
    const f15_card_frame f={session,route,now(),1,1,1,source.width,source.height,uint32_t(source.stride)};
    apply(f15_banner_provider_frame(&owner,now(),&f,source.data(),source.size()));
    assert(!f15_banner_provider_ready(&owner) && last.length==F15_CARD_HEADER+F15_CARD_PAYLOAD);
    for(int y=0;y<source.height;++y)
        assert(!std::memcmp(last.output+F15_CARD_HEADER+y*F15_CARD_STRIDE,
                            source.data()+y*source.stride,F15_CARD_STRIDE));
    std::fill(source.bytes.begin(),source.bytes.end(),0x59); // release immediately
    expected_deadline=route+F15_RX_MAX_AGE_MS;
    right=turn;
}

void exchange(uint32_t event) {
    send_bytes(last.length);
    receive(event);
}

void pair(bool turn,bool dashboard) {
    queue_picture(turn,dashboard);
    exchange(F15_READ_CLEAR);
    queue_picture(turn,dashboard);
    exchange(F15_READ_BITMAP);
}

void retire(uint32_t reason) {
    assert(visible);
    apply(f15_banner_provider_finish(&owner,now(),reason),F15_READ_NONE,true);
    assert(!visible && last.length==F15_CARD_HEADER);
    exchange(reason);
    assert(!last.length && !f15_banner_provider_ready(&owner));
}
} // namespace

int main(int argc,char **argv) {
    assert(argc==2 && signal(SIGPIPE,SIG_IGN)!=SIG_ERR);
    auto file=std::fopen("turns.bgra","rb");
    assert(file && std::fread(reference,1,sizeof reference,file)==sizeof reference);
    assert(std::fgetc(file)==EOF && !std::fclose(file));
    for(int fd:{STDIN_FILENO,STDOUT_FILENO}) {
        const int flags=fcntl(fd,F_GETFL);
        assert(flags>=0 && !fcntl(fd,F_SETFL,flags|O_NONBLOCK));
    }
    stop_at=now()+10000;
    apply(f15_banner_provider_open(&owner,now(),session));
    receive(F15_READ_READY);
    pair(true,false);
    if(!std::strcmp(argv[1],"end")) {
        // Leave the receiver's expiry unread. Withdraw locally first, then
        // drain its independent notification halfway through a fresh record.
        pause_until(visible);
        apply(f15_banner_provider_read(&owner,now(),nullptr,0),F15_READ_EXPIRED);
        queue_picture(true,false);
        send_bytes(23);
        receive(F15_READ_EXPIRED);
        assert(!f15_banner_provider_ready(&owner));
        exchange(F15_READ_CLEAR);
        queue_picture(true,false);
        exchange(F15_READ_BITMAP);
        pair(false,false);
        pair(false,true);
        queue_picture(false,true,true);
        exchange(F15_READ_CLEAR);
        pair(true,true);
        retire(F15_READ_END);
    } else if(!std::strcmp(argv[1],"stream")) {
        // Two new captures per route observation. The second may confirm
        // the cue but cannot renew the first deadline.
        uint64_t observation=0;
        const auto start=now();
        for(unsigned i=0;i<16;++i) {
            pause_until(start+333*i);
            if(!(i%2)) observation=now();
            queue_picture((i/4)%2==0,i>=8,false,observation);
            exchange(i && i%4==0 ? F15_READ_CLEAR : F15_READ_BITMAP);
        }
        retire(F15_READ_END);
    } else if(!std::strcmp(argv[1],"factory")) {
        // A late bitmap already in the pipe cannot restore a retired turn.
        queue_picture(true,false);
        send_bytes(last.length);
        receive(F15_READ_NONE,19);
        retire(F15_READ_FACTORY);
    } else if(!std::strcmp(argv[1],"interrupted") || !std::strcmp(argv[1],"lost")) {
        queue_picture(false,true);
        assert(visible);
        if(!std::strcmp(argv[1],"lost")) {
            // Permission vanished before writing. Discard even the queued image.
            apply(f15_banner_provider_abort(&owner,F15_READ_REVOKED),F15_READ_REVOKED);
        } else {
            send_bytes(F15_CARD_HEADER+31);
            assert(visible);
            apply(f15_banner_provider_finish(&owner,now(),F15_READ_REVOKED),F15_READ_REVOKED);
        }
        assert(!visible && !last.length && !f15_banner_provider_ready(&owner));
    } else if(!std::strcmp(argv[1],"yield")) retire(F15_READ_YIELD);
    else {
        assert(!std::strcmp(argv[1],"revoked"));
        retire(F15_READ_REVOKED);
    }
}
