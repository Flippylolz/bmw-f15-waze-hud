// Public SDK only. Exercise independent evidence, local pixels and expiry.
#include "f15_card.h"
#include "banner_fixture.hpp"
#include <algorithm>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
using f15card_test::Banner;
const uint64_t session=(uint64_t(1)<<43)+17;
const uint64_t start=(uint64_t(1)<<35)+50;
static f15_card card;

f15_card_frame observed(uint64_t captured, uint64_t route=0) {
    return {session,route ? route : captured,captured,1,1,1,1440,540,5760};
}

void check(const f15_provider_result &r, uint32_t expected, uint64_t wake=0) {
    const auto &d=r.display;
    assert(d.event==expected && !r.output && !r.length && !d.consumed);
    assert(r.wake_ms==wake && f15_card_deadline(&card)==wake);
    assert(bool(d.bgra)==(expected==F15_READ_BITMAP));
    if (expected==F15_READ_BITMAP) assert(d.expires_ms==wake && wake && !d.clear);
    if (expected>=F15_READ_CLEAR) {
        assert(d.clear && !d.expires_ms);
        for (auto v:card.surface) assert(!v);
    }
    if (f15_read_terminal(expected)) assert(!card.session && !wake);
}

f15_provider_result push(const Banner &b, uint64_t captured, uint64_t route=0) {
    auto f=observed(captured,route);
    f.stride=b.stride;
    return f15_card_push(&card,captured+1,&f,b.data(),b.size());
}

void fresh() {
    assert(f15_card_open(&card,session));
    assert(!f15_card_deadline(&card));
}

void visible_uturns() {
    for(bool split:{false,true}) for(bool right:{false,true}) {
        Banner b(right,split);
        assert(f15_card_open_units(&card,session,F15_CARD_METRIC));
        check(push(b,start),F15_READ_NONE,start+1200);
        b.returning(right,split);
        check(push(b,start+1),F15_READ_NONE,start+1201);
        check(push(b,start+2),F15_READ_BITMAP,start+1202);
        // The authorized semantic path should draw exactly the same glyph
        // and lettering. These independent inputs have the same meaning.
        static f15_maneuver_session reference;
        assert(f15_maneuver_open(&reference,start,session,1));
        for(unsigned i=1;i<=2;++i) {
            const auto time=start+i;
            const f15_maneuver_sample turn={{session,1,time,time,1,1,F15_MANEUVER_AVAILABLE},
                time,1,right ? F15_MANEUVER_UTURN_RIGHT : F15_MANEUVER_UTURN_LEFT,100};
            const auto actual=f15_maneuver_push(&reference,time,&turn).display;
            if(i==1) assert(actual.event==F15_READ_NONE);
            else assert(actual.event==F15_READ_BITMAP && !std::memcmp(card.surface,actual.bgra,F15_READ_BYTES));
        }
        f15_maneuver_stop(&reference,F15_READ_END);
        b.returning(!right,split);
        check(push(b,start+3),F15_READ_CLEAR,start+1203);
        check(push(b,start+4),F15_READ_BITMAP,start+1204);
        check(f15_card_tick(&card,start+1204),F15_READ_EXPIRED);
    }
}

void selected_units() {
    assert(!f15_card_open_units(nullptr,session,F15_CARD_METRIC));
    assert(!f15_card_open_units(&card,0,F15_CARD_IMPERIAL));
    for(bool split:{false,true}) for(bool metric:{false,true}) {
        const auto family=metric ? F15_CARD_METRIC : F15_CARD_IMPERIAL;
        Banner m(true,split),mi=m;
        mi.miles(split);
        const auto &same=metric ? m : mi, &other=metric ? mi : m;
        assert(f15_card_open_units(&card,session,family));
        check(push(same,start+1,start),F15_READ_NONE,start+1200);
        check(push(same,start+2),F15_READ_BITMAP,start+1202);
        // A contradictory suffix erases a live cue and the pending match.
        check(push(other,start+3),F15_READ_CLEAR);
        check(push(other,start+4),F15_READ_CLEAR);
        check(push(same,start+5),F15_READ_NONE,start+1205);
        check(push(same,start+6),F15_READ_BITMAP,start+1206);
        check(push(same,start+7,start+6),F15_READ_INVALID);
        // Reopening never inherits a unit preference or old picture.
        assert(f15_card_open_units(&card,session+1,family));
        assert(!f15_card_open_units(&card,session,0));
        check(push(same,start+8),F15_READ_CLOSED);
        assert(!f15_card_open_units(&card,session,0x101));
        assert(f15_card_open_units(&card,session,family));
        check(push(same,start+10,start),F15_READ_NONE,start+1200);
        check(push(same,start+20,start+1),F15_READ_INVALID);
    }
}

void positive(bool right, bool split) {
    Banner b(right,split,8);
    auto original=b.bytes;
    const auto sample=observed(start);
    assert(!f15_card_advances(nullptr,&sample));
    assert(!f15_card_advances(&card,nullptr));
    const f15_card closed={};
    assert(!f15_card_advances(&closed,&sample));
    fresh();
    assert(f15_card_advances(&card,&sample) && !f15_card_deadline(&card));
    check(push(b,start),F15_READ_NONE,start+1200);
    assert(!f15_card_advances(&card,&sample));
    check(f15_card_tick(&card,start+3),F15_READ_NONE,start+1200);
    auto visible=push(b,start+101,start+10);
    check(visible,F15_READ_BITMAP,start+1210);
    assert(original==b.bytes);
    unsigned ink=0, numbers=0;
    for (unsigned y=0;y<150;++y) for (unsigned x=0;x<286;++x) {
        auto p=visible.display.bgra+4*(286*y+x);
        if (!p[3]) continue;
        assert(p[3]==255 && y>=20 && y<=120 && x>=40 && x<=278);
        if (x<140) {
            ++ink;
            if (y>90) assert((x<90)==right); // stem on the opposite side
        } else {
            assert(x>=148);
            ++numbers;
        }
    }
    assert(ink>600 && numbers>400);
    check(push(b,start+260,start+10),F15_READ_BITMAP,start+1210);
    auto last=f15_card_tick(&card,start+1209);
    check(last,F15_READ_NONE,start+1210);
    assert(last.display.expires_ms==start+1210);
    check(f15_card_tick(&card,start+1210),F15_READ_EXPIRED);
    check(f15_card_tick(&card,start+1211),F15_READ_NONE);
    check(push(b,start+1212),F15_READ_NONE,start+2412);
    check(push(b,start+2412),F15_READ_EXPIRED,start+3612);
    check(push(b,start+2420),F15_READ_BITMAP,start+3620);
    check(f15_card_stop(&card,F15_READ_END),F15_READ_END);
}

void invalid() {
    Banner b;
    auto f=observed(start);
    assert(!f15_card_open(nullptr,session) && !f15_card_deadline(nullptr));
    assert(!f15_card_open(&card,0));
    check(f15_card_stop(nullptr,F15_READ_END),F15_READ_CLOSED);
    check(f15_card_stop(&card,F15_READ_END),F15_READ_CLOSED);
    check(f15_card_tick(nullptr,start),F15_READ_CLOSED);
    check(push(b,start),F15_READ_CLOSED);
    fresh();
    check(f15_card_push(&card,start,nullptr,b.data(),b.size()),F15_READ_INVALID);
    fresh();
    check(f15_card_push(&card,start,&f,nullptr,b.size()),F15_READ_INVALID);
    fresh();
    check(f15_card_push(&card,start,&f,b.data(),b.size()-1),F15_READ_INVALID);
    fresh();
    check(f15_card_push(&card,start,&f,b.data(),b.size()+1),F15_READ_INVALID);
    fresh();
    check(f15_card_tick(&card,0),F15_READ_INVALID);
    for (auto reason:{0,F15_READ_CLOSED+1}) {
        fresh();
        check(f15_card_stop(&card,reason),F15_READ_INVALID);
    }
    for (auto reason:{F15_READ_FACTORY,F15_READ_YIELD,F15_READ_EOF,F15_READ_IO_ERROR,F15_READ_REVOKED}) {
        fresh();
        check(push(b,start),F15_READ_NONE,start+1200);
        check(push(b,start+20),F15_READ_BITMAP,start+1220);
        check(f15_card_stop(&card,reason),reason);
    }
    auto bad=[&](f15_card_frame frame,uint64_t now=start,uint32_t code=F15_READ_INVALID) {
        fresh();
        check(f15_card_push(&card,now,&frame,b.data(),b.size()),code);
    };
    f.session+=1; bad(f);
    f=observed(start);
    f.route_ms=0; bad(f);
    bad(observed(start,start+1));
    bad(observed(start+1));
    bad(observed(start,start-1200));
    bad(observed(UINT64_MAX-1199),UINT64_MAX);
    f=observed(start);
    for (auto w:{900U,800U,750U,711U,288U,UINT32_MAX}) { f.width=w; bad(f); }
    f=observed(start); f.height=480; bad(f);
    f=observed(start); f.stride=5759; bad(f); f.stride=65537; bad(f);
    f=observed(start); f.permitted=0; bad(f,start,F15_READ_REVOKED);
    f=observed(start); f.visible=2; bad(f,start,F15_READ_REVOKED);
    f=observed(start); f.waze_guiding=0; bad(f,start,F15_READ_REVOKED);
    fresh();
    check(push(b,start),F15_READ_NONE,start+1200);
    check(push(b,start),F15_READ_INVALID);
    fresh();
    check(push(b,start),F15_READ_NONE,start+1200);
    check(push(b,start+5,start-1),F15_READ_INVALID);
    fresh();
    check(push(b,start),F15_READ_NONE,start+1200);
    check(f15_card_tick(&card,start-1),F15_READ_INVALID);
}

void change() {
    Banner a, b(false), c(false,true);
    fresh();
    check(push(a,start),F15_READ_NONE,start+1200);
    check(push(b,start+10),F15_READ_NONE,start+1210);
    check(push(b,start+20),F15_READ_BITMAP,start+1220);
    check(push(c,start+30),F15_READ_CLEAR,start+1230);
    check(push(c,start+40),F15_READ_BITMAP,start+1240);
    std::fill(c.bytes.begin(),c.bytes.end(),0);
    check(push(c,start+50),F15_READ_CLEAR);
    check(push(a,start+60),F15_READ_NONE,start+1260);
    check(push(a,start+70),F15_READ_BITMAP,start+1270);
    auto f=observed(start+80);
    f.visible=0;
    check(f15_card_push(&card,start+80,&f,a.data(),a.size()),F15_READ_REVOKED);
    check(push(a,start+90),F15_READ_CLOSED);
}

// No pictures, coordinates or route labels enter the semantic session.
// All events below are synthetic reports from one scripted owner.
static f15_maneuver_session route;
const uint64_t generation=(uint64_t(1)<<34)+9;
const uint64_t step=(uint64_t(1)<<33)+1;

f15_maneuver_sample turn(uint64_t ms, unsigned direction=F15_MANEUVER_RIGHT,
                         unsigned metres=100, uint64_t index=step) {
    return {{session,generation,ms,ms+2,1,1,F15_MANEUVER_AVAILABLE},ms+1,index,direction,metres};
}

void result(const f15_provider_result &r, unsigned code, uint64_t wake=0) {
    const auto &d=r.display;
    assert(d.event==code && !d.consumed && !r.length && !r.output && r.wake_ms==wake);
    assert(bool(d.bgra)==(code==F15_READ_BITMAP) && bool(d.clear)==(code>=F15_READ_CLEAR));
    if (d.bgra) assert(d.expires_ms==wake && wake);
    if (d.clear) {
        assert(!d.expires_ms);
        for (auto v:route.card.surface) assert(!v);
    }
    if (f15_read_terminal(code)) {
        static const uint8_t zero[sizeof route]={};
        assert(!wake && !std::memcmp(&route,zero,sizeof route));
    }
}

f15_provider_result offer(const f15_maneuver_sample &sample) {
    return f15_maneuver_push(&route,sample.status.priority_ms+1,&sample);
}

void begin_route() {
    assert(f15_maneuver_open(&route,start,session,generation));
    result(offer(turn(start)),F15_READ_NONE,start+1200);
    result(offer(turn(start+10)),F15_READ_BITMAP,start+1210);
}

void independent_turns() {
    for (bool right:{true,false}) {
        const unsigned dir=right ? F15_MANEUVER_RIGHT : F15_MANEUVER_LEFT;
        // Even when the visible stream has confirmed the exact same turn
        // the independent owner still needs a second observation.
        Banner pixels(right);
        fresh();
        check(push(pixels,start),F15_READ_NONE,start+1200);
        const auto example=push(pixels,start+10);
        check(example,F15_READ_BITMAP,start+1210);
        assert(f15_maneuver_open(&route,start,session,generation));
        result(offer(turn(start+20,dir)),F15_READ_NONE,start+1220);
        const auto actual=offer(turn(start+30,dir));
        result(actual,F15_READ_BITMAP,start+1230);
        assert(!std::memcmp(actual.display.bgra,example.display.bgra,F15_READ_BYTES));
        check(f15_card_stop(&card,F15_READ_END),F15_READ_END);
        // A fresh monitor can withdraw a card but cannot keep it alive.
        auto current=turn(start+1200,dir).status;
        const auto last=f15_maneuver_tick(&route,start+1229,&current);
        result(last,F15_READ_NONE,start+1230);
        assert(last.display.expires_ms==start+1230);
        result(f15_maneuver_tick(&route,start+1230,&current),F15_READ_EXPIRED);
        result(offer(turn(start+1240,dir)),F15_READ_NONE,start+2440);
        result(offer(turn(start+1250,dir)),F15_READ_BITMAP,start+2450);
        result(offer(turn(start+1260,dir,100,step+1)),F15_READ_CLEAR,start+2460);
        result(offer(turn(start+1270,dir,100,step+1)),F15_READ_BITMAP,start+2470);
        result(f15_maneuver_stop(&route,F15_READ_END),F15_READ_END);
    }
    // Distance changes cannot leave the old number visible. Recheck a
    // sequence beyond 30 seconds with no foreground or screen feed.
    begin_route();
    uint64_t t=start+20;
    for (unsigned m:{1500u,450u,320u,301u,300u,250u,100u,50u,40u,10u,9u,1u}) {
        result(offer(turn(t,F15_MANEUVER_RIGHT,m)),F15_READ_CLEAR,t+1200);
        for (int i=0;i<6;++i) {
            t+=500;
            result(offer(turn(t,F15_MANEUVER_RIGHT,m)),F15_READ_BITMAP,t+1200);
            assert(std::to_string(m)==route.card.digits);
        }
        t+=10;
    }
    assert(t>start+30000);
    result(offer(turn(t,F15_MANEUVER_LEFT,1)),F15_READ_CLEAR,t+1200);
    result(offer(turn(t+10,F15_MANEUVER_LEFT,1)),F15_READ_BITMAP,t+1210);
    result(offer(turn(t+20,0)),F15_READ_CLEAR);
    result(offer(turn(t+30,257)),F15_READ_CLEAR);
    result(offer(turn(t+40,F15_MANEUVER_LEFT,0)),F15_READ_CLEAR);
    result(offer(turn(t+50,F15_MANEUVER_RIGHT,1501)),F15_READ_CLEAR);
    result(offer(turn(t+60,F15_MANEUVER_RIGHT,UINT32_MAX)),F15_READ_CLEAR);
    result(offer(turn(t+70)),F15_READ_NONE,t+1270);
    result(offer(turn(t+1270)),F15_READ_EXPIRED,t+2470);
    result(offer(turn(t+1290)),F15_READ_BITMAP,t+2490);
    result(f15_maneuver_stop(&route,F15_READ_EOF),F15_READ_EOF);
    result(offer(turn(t+1300)),F15_READ_CLOSED);
}

// A 120 m left U-turn exercises the same cue in both reported layouts.
// The right U-turn is a generated mirror. The owner never receives pixels.
void independent_uturns() {
    for (bool right:{false,true}) {
        const auto dir=right ? F15_MANEUVER_UTURN_RIGHT : F15_MANEUVER_UTURN_LEFT;
        const auto other=right ? F15_MANEUVER_UTURN_LEFT : F15_MANEUVER_UTURN_RIGHT;
        const auto plain=right ? F15_MANEUVER_RIGHT : F15_MANEUVER_LEFT;
        assert(f15_maneuver_open(&route,start,session,generation));
        result(offer(turn(start,dir,120)),F15_READ_NONE,start+1200);
        result(offer(turn(start+10,plain,120)),F15_READ_NONE,start+1210);
        result(offer(turn(start+20,dir,120)),F15_READ_NONE,start+1220);
        const auto confirmed=offer(turn(start+30,dir,120));
        result(confirmed,F15_READ_BITMAP,start+1230);
        assert(!std::strcmp(route.card.digits,"120"));
        // Check the wide shoulder of the downward arrow on the correct side.
        const uint8_t* row=confirmed.display.bgra+4*F15_READ_WIDTH*90;
        assert(row[4*(right ? 95 : 84)]==255 && row[4*(right ? 84 : 95)]==0);
        result(offer(turn(start+40,other,120)),F15_READ_CLEAR,start+1240);
        result(offer(turn(start+50,other,120)),F15_READ_BITMAP,start+1250);
        result(offer(turn(start+60,other,120,step+1)),F15_READ_CLEAR,start+1260);
        result(offer(turn(start+70,other,120,step+1)),F15_READ_BITMAP,start+1270);
        result(offer(turn(start+80,other,119,step+1)),F15_READ_CLEAR,start+1280);
        result(offer(turn(start+90,other,119,step+1)),F15_READ_BITMAP,start+1290);
        result(offer(turn(start+100,other,119,step)),F15_READ_INVALID);

        assert(f15_maneuver_open(&route,start,session,generation));
        result(offer(turn(start,dir,120)),F15_READ_NONE,start+1200);
        result(offer(turn(start+10,dir,120)),F15_READ_BITMAP,start+1210);
        result(offer(turn(start+20,plain,120)),F15_READ_CLEAR,start+1220);
        result(offer(turn(start+30,dir,120)),F15_READ_NONE,start+1230);
        result(offer(turn(start+40,dir,120)),F15_READ_BITMAP,start+1240);
        auto warning=turn(start+50).status;
        warning.priority=F15_MANEUVER_WARNING;
        result(f15_maneuver_tick(&route,start+53,&warning),F15_READ_YIELD);
        result(offer(turn(start+60,dir,120)),F15_READ_CLOSED);

        // A monitor update never extends the original turn's deadline.
        assert(f15_maneuver_open(&route,start,session,generation));
        result(offer(turn(start,dir,120)),F15_READ_NONE,start+1200);
        result(offer(turn(start+10,dir,120)),F15_READ_BITMAP,start+1210);
        auto current=turn(start+1200).status;
        result(f15_maneuver_tick(&route,start+1209,&current),F15_READ_NONE,start+1210);
        result(f15_maneuver_tick(&route,start+1210,&current),F15_READ_EXPIRED);
        result(offer(turn(start+1220,dir,120)),F15_READ_NONE,start+2420);
        auto late=turn(start+2430,dir,120);
        late.status.route_ms=start+1230;
        result(f15_maneuver_push(&route,start+2433,&late),F15_READ_REVOKED);
    }

    // Neither visual U-turn codes nor raw renderer values are SDK turns.
    for (unsigned invalid:{3u,4u,8u,9u,20u,267u,268u,UINT32_MAX}) {
        begin_route();
        result(offer(turn(start+20,invalid,120)),F15_READ_CLEAR);
        result(offer(turn(start+30,invalid,120)),F15_READ_CLEAR);
        result(offer(turn(start+40,F15_MANEUVER_UTURN_LEFT,120)),F15_READ_NONE,start+1240);
        result(f15_maneuver_stop(&route,F15_READ_END),F15_READ_END);
    }
}

void independent_limits() {
    assert(!f15_maneuver_open(nullptr,start,session,generation));
    assert(!f15_maneuver_open(&route,0,session,generation));
    assert(!f15_maneuver_open(&route,UINT64_MAX-1199,session,generation));
    assert(!f15_maneuver_open(&route,start,0,generation));
    assert(!f15_maneuver_open(&route,start,session,0));
    result(f15_maneuver_stop(nullptr,F15_READ_END),F15_READ_CLOSED);
    result(f15_maneuver_tick(nullptr,start,nullptr),F15_READ_CLOSED);
    result(f15_maneuver_push(nullptr,start,nullptr),F15_READ_CLOSED);
    begin_route();
    result(f15_maneuver_push(&route,start+20,nullptr),F15_READ_INVALID);
    begin_route();
    result(f15_maneuver_tick(&route,start+20,nullptr),F15_READ_REVOKED);
    begin_route();
    auto valid=turn(start+20);
    result(f15_maneuver_tick(&route,start+12,&valid.status),F15_READ_INVALID);
    auto reject=[&](f15_maneuver_sample sample,unsigned why=F15_READ_REVOKED) {
        begin_route();
        result(f15_maneuver_push(&route,start+23,&sample),why);
        result(offer(valid),F15_READ_CLOSED);
    };
    auto bad=valid;
    bad.status.session++; reject(bad);
    bad=valid; bad.status.generation++; reject(bad);
    bad=valid; bad.status.waze_guiding=0; reject(bad);
    bad=valid; bad.status.permitted=2; reject(bad);
    bad=valid; bad.status.priority=0; reject(bad);
    bad=valid; bad.status.priority=257; reject(bad);
    bad=valid; bad.status.route_ms=start-1; reject(bad);
    bad=valid; bad.status.priority_ms=start-1; reject(bad);
    bad=valid; bad.status.route_ms=start+9; reject(bad);
    bad=valid; bad.status.priority_ms=start+11; reject(bad);
    bad=valid; bad.status.route_ms=start+24; reject(bad);
    bad=valid; bad.status.priority_ms=start+24; reject(bad);
    bad=valid; bad.status.route_ms=start+10; reject(bad,F15_READ_INVALID);
    bad=valid; bad.observed_ms=start+11; reject(bad,F15_READ_INVALID);
    bad=valid; bad.status.priority_ms=start+12; reject(bad,F15_READ_INVALID);
    bad=valid; bad.status.route_ms=start+22; reject(bad,F15_READ_INVALID);
    bad=valid; bad.status.priority_ms=start+20; reject(bad,F15_READ_INVALID);
    bad=valid; bad.step=0; reject(bad,F15_READ_INVALID);
    bad=valid; bad.step--; reject(bad,F15_READ_INVALID);
    begin_route();
    result(f15_maneuver_push(&route,start+1220,&valid),F15_READ_REVOKED);
    // Both samples below would be newer than the last rendered turn.
    // A monitor update overtook them. Neither clock may roll back to
    // describe an earlier route or owner even if the other is current.
    for (bool old_route:{false,true}) {
        begin_route();
        auto monitor=turn(start+40).status;
        result(f15_maneuver_tick(&route,start+42,&monitor),F15_READ_NONE,start+1210);
        auto late=turn(start+40);
        if (old_route) late.status.route_ms-=10;
        else late.status.priority_ms-=1;
        result(f15_maneuver_push(&route,start+43,&late),F15_READ_REVOKED);
    }
    // A route change may retain the connection. A queued sample with
    // fresh times from its old generation still cannot restore guidance.
    assert(f15_maneuver_open(&route,start,session,generation+1));
    auto newer=turn(start+10);
    newer.status.generation++;
    result(offer(newer),F15_READ_NONE,start+1210);
    result(offer(valid),F15_READ_REVOKED);
    begin_route();
    result(offer(turn(UINT64_MAX-1199)),F15_READ_INVALID);
    for (unsigned priority:{F15_MANEUVER_BMW,F15_MANEUVER_WARNING,F15_MANEUVER_OCCUPIED}) {
        begin_route();
        auto monitor=valid.status;
        result(f15_maneuver_tick(&route,start+23,&monitor),F15_READ_NONE,start+1210);
        monitor.priority=priority;
        result(f15_maneuver_tick(&route,start+24,&monitor),
               priority==F15_MANEUVER_BMW ? F15_READ_FACTORY : F15_READ_YIELD);
        result(offer(turn(start+30)),F15_READ_CLOSED);
    }
}
}

#include "display_handoff.hpp"
int main() {
    delivery_test::run();
    selected_units();
    visible_uturns();
    independent_turns();
    independent_uturns();
    independent_limits();
    invalid();
    for (bool right:{true,false}) for (bool split:{false,true}) positive(right,split);
    change();
    std::puts("Visible Waze banners and independent turns and U-turns passed freshness, handback and revocation.");
}
