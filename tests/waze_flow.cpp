// Public SDK only. Exercise independent evidence, local pixels and expiry.
#include "f15_card.h"
#include "banner_fixture.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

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
}

int main() {
    invalid();
    for (bool right:{true,false}) for (bool split:{false,true}) positive(right,split);
    change();
    std::puts("Visible Waze and F15 symbols passed both layouts, freshness, handback and revocation.");
}
