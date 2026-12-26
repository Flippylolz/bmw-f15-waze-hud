// Public-API state model for generated semantic reports. No SDK internals,
// pixel oracle, external clock or hardware. One isolated owner per script.
#include "f15_card.h"
#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <string>

namespace {
f15_owner owner;
const uint64_t start = uint64_t(1) << 35;
const uint64_t age = 1200;
unsigned scripts, actions, pictures, denials, clock_cases, accepted, blocked, delayed;
#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "Owner challenge failed at line %d, script %u, action %u\n", \
                 __LINE__,scripts,actions); std::exit(1); } } while (0)

f15_display_status status(uint64_t id,uint64_t now,uint64_t step) {
    return {{id,id,now-1,now,1,1,F15_MANEUVER_AVAILABLE},id,step};
}
f15_maneuver_sample source(uint64_t id,uint64_t now,uint64_t step,char label='L') {
    unsigned turn=label=='L' ? F15_MANEUVER_UTURN_LEFT :
                  label=='R' ? F15_MANEUVER_UTURN_RIGHT : 0;
    return {{id,id,now-3,now-1,1,1,F15_MANEUVER_AVAILABLE},now-2,step,
            turn,turn ? (label=='L' ? 120u : 80u) : 0u};
}
void withdrawn(f15_provider_result r) {
    CHECK(f15_read_terminal(r.display.event) && r.display.clear && !r.display.bgra);
    CHECK(!r.wake_ms && !r.display.expires_ms && !r.output && !r.length);
}

// A pending delivery is either the very first ticket or its replacement.
// There is no need to inspect a ticket's internal identifiers, or to read any
// owner fields. The expected lease follows the original source observation.
struct Model {
    uint64_t id=++scripts, now=start, step=1, due=0, visible=0;
    char previous=0;
    bool open=true, pending=false, original=false;
    f15_owner_ticket first={}, latest={};

    Model() { CHECK(f15_owner_open(&owner,now,id,id,id)); }
    void discard() { previous=0; due=visible=0; pending=false; }
    void act(char op) {
        ++actions;
        // E/H tick at or after the first deadline. B/X/Y attempt delivery
        // just before, at or after the pending deadline. No invented ticks.
        uint64_t wake=visible ? visible : due;
        now+=4;
        if (op=='E' || op=='H') now=std::max(now,wake+(op=='H'));
        if (op=='B' && due) now=std::max(now,due-1);
        if (op=='X' || op=='Y') now=std::max(now,due+(op=='Y'));
        bool clear=visible && visible<=now;
        if (clear) visible=0;
        if (due && due<=now) discard();
        if (op=='S') ++step;
        auto d=status(id,now,step);
        f15_provider_result r;
        bool picture=false;
        if (op=='L' || op=='R' || op=='Z') {
            auto f=source(id,now,step,op);
            f15_owner_ticket received={};
            r=f15_owner_push(&owner,now,&f,&d,&received);
            bool match=open && op!='Z' && previous==op;
            CHECK((received.session!=0)==match);
            if (match) {
                original=!first.session;
                if (original) first=received;
                latest=received;
                pending=true;
            } else {
                clear=true;
                discard();
            }
            if (open && op!='Z') { previous=op; due=now-3+age; }
        } else if (op=='C') {
            r=f15_owner_stop(&owner,F15_READ_END);
            open=false;
        } else if (op=='S' || op=='T' || op=='E' || op=='H' || op=='W') {
            if (op=='S') { clear=true; discard(); }
            if (op=='W') { d.owner.priority=F15_MANEUVER_WARNING; open=false; }
            r=f15_owner_tick(&owner,now,&d);
        } else {
            CHECK(op=='A' || op=='F' || op=='B' || op=='X' || op=='Y');
            r=f15_owner_take(&owner,now,&d,op=='F' ? first : latest);
            picture=open && pending && (op!='F' || original);
            pending=false;
            if (picture) visible=due;
            else open=false;
        }
        if (!open) {
            discard();
            withdrawn(r);
            return;
        }
        CHECK(!f15_read_terminal(r.display.event));
        CHECK(!clear || r.display.clear);
        CHECK(!r.display.clear || !visible || picture);
        CHECK(!r.wake_ms || r.wake_ms>now);
        CHECK((r.display.event==F15_READ_BITMAP)==picture);
        CHECK((r.display.bgra!=nullptr)==picture && !r.length && !r.output);
        CHECK(r.display.expires_ms==visible && r.wake_ms==(visible ? visible : due));
        if (picture) {
            ++pictures;
            CHECK(visible>now && visible-now<=age);
            CHECK(f15_display_retire_at(&r,now,1)==(visible-now>1 ? visible-1 : 0));
        }
    }

    // Queued, displayed, or older display with a replacement waiting.
    void prepare(int stage) {
        act('L'); act('L');
        if (stage) act('A');
        if (stage==2) act('L');
    }
};

void permutations() {
    // L/R are two different labels, Z unavailable, A/F latest/first ticket,
    // S step advance, T monitor, W warning, C cancellation.
    for (std::string word:{"LLSAT","RRSAL","LZALF","LLCAF","LLWAF",
                           "LLEAF","LLHAF","LLBAT","LLXAT","LLYAT","RRTAC"}) {
        std::sort(word.begin(),word.end());
        do {
            for (int stage=0;stage<3;++stage) {
                Model m;
                m.prepare(stage);
                for (char op:word) m.act(op);
                m.act('C');
            }
        } while (std::next_permutation(word.begin(),word.end()));
    }
}

// Move each source clock independently across its last used value. A
// monitor is a separate lower bound. It cannot reset a source watermark.
void clocks() {
    for (int stage=0; stage<3; ++stage)  // candidate, queued, unavailable
    for (int hops=0; hops<=2; ++hops)
    for (int floor=0; floor<=2; ++floor)
    for (int route=-1; route<=2; ++route)
    for (int observed=-1; observed<=2; ++observed)
    for (int priority=-1; priority<=2; ++priority) {
        uint64_t id=++scripts;
        ++clock_cases;
        CHECK(f15_owner_open(&owner,start,id,id,id));
        f15_owner_ticket token={};
        if (stage==1) {
            auto a=source(id,start+100,1);
            auto d=status(id,start+100,1);
            CHECK(f15_owner_push(&owner,start+100,&a,&d,&token).display.clear);
        }
        auto a=source(id,start+150,1,stage==2 ? 'Z' : 'L');
        a.status.route_ms=start+105;
        a.observed_ms=start+140;
        a.status.priority_ms=start+150;
        auto d=status(id,start+150,1);
        d.owner.route_ms=a.status.route_ms;
        CHECK(!f15_read_terminal(f15_owner_push(&owner,start+150,&a,&d,&token).display.event));
        CHECK((token.session!=0)==(stage==1));
        d.owner.route_ms+=floor;
        d.owner.priority_ms+=floor;
        for (int step=0;step<=hops;++step) {
            d.step=1+step;
            auto r=f15_owner_tick(&owner,start+150+floor,&d);
            CHECK(!f15_read_terminal(r.display.event) && !r.display.bgra);
            if (step) CHECK(r.display.clear && !r.wake_ms);
        }
        auto b=source(id,start+154,d.step);
        b.status.route_ms=a.status.route_ms+route;
        b.observed_ms=a.observed_ms+observed;
        b.status.priority_ms=a.status.priority_ms+priority;
        d=status(id,start+154,d.step);
        auto r=f15_owner_push(&owner,start+154,&b,&d,&token);
        bool accept=route>0 && observed>0 && priority>0 && route>=floor && priority>=floor;
        if (accept==f15_read_terminal(r.display.event)) {
            if (accept) ++blocked;
            else ++accepted;
        } else if (!accept) {
            withdrawn(r);
            CHECK(!token.session);
        } else {
            CHECK((token.session!=0)==(!hops && stage!=2));
            if (!token.session) {
                auto c=source(id,start+160,d.step);
                d=status(id,start+160,d.step);
                r=f15_owner_push(&owner,start+160,&c,&d,&token);
                CHECK(!r.display.bgra && token.session);
                b=c;
            }
            d=status(id,start+164,d.step);
            r=f15_owner_take(&owner,start+164,&d,token);
            CHECK(r.display.bgra && r.display.expires_ms==b.status.route_ms+age);
        }
        withdrawn(f15_owner_stop(&owner,F15_READ_END));
    }
}

// Inject a single change at each decision point, then try to rescue the
// old ticket with a healthy monitor. A veto must retire both endpoints.
void vetoes() {
    for (int stage=0; stage<3; ++stage)
    for (int where=0; where<4; ++where)  // tick, take, offer monitor, offer source
    for (int fault=0; fault<16; ++fault) {
        if (stage==1 && where==1) continue;  // already consumed
        if (!where && fault>=13) continue;   // tick may observe an advancing step
        if (where==3 && (fault==12 || fault>=14)) continue;
        Model m;
        m.act('T'); m.act('S'); m.prepare(stage);
        auto now=m.now+5;
        auto d=status(m.id,now,m.step);
        auto f=source(m.id,now,m.step);
        auto &s=where==3 ? f.status : d.owner;
        auto &step=where==3 ? f.step : d.step;
        switch (fault) {
        case 0: ++s.session; break;
        case 1: ++s.generation; break;
        case 2: s.waze_guiding=0; break;
        case 3: s.permitted=0; break;
        case 4: s.priority=F15_MANEUVER_BMW; break;
        case 5: s.priority=F15_MANEUVER_WARNING; break;
        case 6: s.priority=F15_MANEUVER_OCCUPIED; break;
        case 7: s.priority=0; break;
        case 8: s.route_ms=start+1; break;
        case 9: s.priority_ms=now+1; break;
        case 10: step=0; break;
        case 11: --step; break;
        case 12: ++d.destination; break;
        case 13: ++step; break;
        case 14: --s.priority_ms; break;
        case 15: s.route_ms=m.now; break; // predates the new source or ties enqueue
        }
        if (!where) withdrawn(f15_owner_tick(&owner,now,&d));
        else if (where==1) withdrawn(f15_owner_take(&owner,now,&d,m.latest));
        else {
            f15_owner_ticket token={};
            withdrawn(f15_owner_push(&owner,now,&f,&d,&token));
            CHECK(!token.session);
        }
        auto restored=status(m.id,now+1,m.step);
        withdrawn(f15_owner_take(&owner,now+1,&restored,m.latest));
        ++denials;
    }
}

// A delayed monitor may still be fresh itself. Neither a late observation
// nor subsequent on-time observations can renew the original lease.
void deadlines() {
    for (int stage=0; stage<=1; ++stage)
    for (unsigned lag:{0,1,2,5,6,7,100,1200})
    for (bool fresh:{false,true}) {
        Model m;
        m.prepare(stage);
        ++delayed;
        auto at=m.due+lag;
        auto d=status(m.id,fresh ? at : m.now,m.step);
        auto r=f15_owner_tick(&owner,at,&d);
        bool stale=at-d.owner.route_ms>=age;
        if (stale) withdrawn(r);
        else {
            CHECK(r.display.event==F15_READ_EXPIRED && r.display.clear);
            CHECK(!r.display.bgra && !r.display.expires_ms && !r.wake_ms);
        }
        for (int i=1;i<=5;++i) {
            d=status(m.id,at+i,m.step);
            r=f15_owner_tick(&owner,at+i,&d);
            if (stale) withdrawn(r);
            else {
                CHECK(r.display.event==F15_READ_NONE);
                CHECK(!r.display.bgra && !r.wake_ms && !r.display.expires_ms);
            }
        }
        d=status(m.id,at+6,m.step);
        withdrawn(f15_owner_take(&owner,at+6,&d,m.latest));
    }
}

}
int main() {
    permutations();
    clocks();
    vetoes();
    deadlines();
    std::printf("Owner model. %u scripts, %u model actions, %u expected images, "
                "%u ownership denials, %u clock cases, %u delayed monitors.\n",
                scripts,actions,pictures,denials,clock_cases,delayed);
    if (accepted || blocked)
        std::printf("%u false acceptances, %u false denials.\n",accepted,blocked);
    CHECK(!accepted && !blocked);
}
