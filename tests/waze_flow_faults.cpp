// Exercise exceptional and inconsistent recognizer outcomes without
// changing the production binary or mutating a real observation.
#include "f15_read_banner.hpp"
#include "banner_fixture.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <new>
namespace f15card {
Reading fake;
bool fail, missing;
bool inject(const unsigned char *,int,int,int,Reading &out) {
    if (fail) throw std::bad_alloc();
    if (missing) return false;
    out=fake;
    return true;
}
}
#define read_banner inject
#include "../src/f15_card.cpp"
#undef read_banner

int main() {
    using namespace f15card;
    using namespace cp::kombi;
    static f15_card s;
    f15card_test::Banner sample;
    // Establish the real reader's baseline before injecting changed labels
    // and failures. The same image, layout and original unit are retained.
    assert(read_banner(sample.data(),sample.width,sample.height,sample.stride,fake));
    assert(fake.direction==DIR_RIGHT && fake.unit==U_M && !std::strcmp(fake.digits,"100"));
    f15_card_frame f{2,10,10,1,1,1,1440,540,5760};
    auto next=[&](uint32_t expected) {
        ++f.route_ms;
        ++f.captured_ms;
        const auto r=f15_card_push(&s,f.captured_ms,&f,sample.data(),sample.size());
        assert(r.display.event==expected && bool(r.display.clear)==(expected>=F15_READ_CLEAR));
        if (expected>=F15_READ_CLEAR) for (auto v:s.surface) assert(!v);
    };
    assert(f15_card_open(&s,2));
    next(F15_READ_NONE);
    next(F15_READ_BITMAP);
    // A missing label withdraws the borrowed drawing immediately. The
    // source remains open, but even an identical return needs a new pair.
    missing=true;
    next(F15_READ_CLEAR);
    assert(s.session==2 && !s.showing && !f15_card_deadline(&s));
    missing=false;
    next(F15_READ_NONE);
    next(F15_READ_BITMAP);
    fake.distance_m=80;
    std::strcpy(fake.digits,"80");
    next(F15_READ_CLEAR);
    next(F15_READ_BITMAP);
    fake={DIR_RIGHT,0,U_FT,24,0,"80"};
    next(F15_READ_CLEAR);
    next(F15_READ_BITMAP);
    fake.unit=42;
    next(F15_READ_CLEAR);
    next(F15_READ_CLEAR); // paint refuses
    fake={999,0,U_M,200,0,"200"};
    next(F15_READ_NONE);
    next(F15_READ_CLEAR); // drawing refuses
    fake={DIR_RIGHT,0,U_M,250,0,"250"};
    next(F15_READ_NONE);
    next(F15_READ_BITMAP);
    fail=true;
    next(F15_READ_IO_ERROR);
    assert(!s.session && !f15_card_deadline(&s));
    std::puts("Recognition exceptions, unit changes and drawing failures retired the previous display.");
}
