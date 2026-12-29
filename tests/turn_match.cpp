// Compare the standalone C++98 archive with the full offline artwork.
// Hand complete labels through the paired C API, then verify every byte.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "f15_turn.hpp"
#include "f15_v6f1.hpp"
#include "f15_card_distance.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

static f15_owner owner;
static uint8_t expected[F15_READ_BYTES];

int main(int argc, char **argv) {
    const bool emit = argc == 2 && !std::strcmp(argv[1], "--emit-bgra");
    if (argc != 1 && !emit) return 2;
    using namespace cp::kombi;
    using namespace f15card;
    const struct { unsigned event; int id; } cases[] = {
        {F15_MANEUVER_LEFT,DIR_LEFT}, {F15_MANEUVER_RIGHT,DIR_RIGHT},
        {F15_MANEUVER_UTURN_LEFT,DIR_UTURN_LEFT}, {F15_MANEUVER_UTURN_RIGHT,DIR_UTURN_RIGHT}
    };
    Reading bad = {DIR_LEFT,0,U_M,1,0,"1"};
    assert(!draw_turn(bad,nullptr));
    bad.exit_number=1;
    assert(!draw_turn(bad,expected));
    bad.exit_number=0;
    bad.unit=U_MI;
    assert(!draw_turn(bad,expected));
    bad.unit=U_M;
    bad.direction=DIR_STRAIGHT;
    assert(!draw_turn(bad,expected));

    unsigned checks = 0;
    for (auto item : cases) for (unsigned m=1; m<=1500; ++m) {
        char label[6];
        std::snprintf(label, sizeof label, "%u",m);
        assert(render_v6f1(item.id,0,expected));
        assert(paint_distance(label,U_M,expected));
        const uint64_t id = 100+checks;
        assert(f15_owner_open(&owner,10,id,2,7));
        f15_maneuver_sample f={{id,2,11,13,1,1,F15_MANEUVER_AVAILABLE},
                               12,1,item.event,m};
        f15_display_status d={{id,2,14,15,1,1,F15_MANEUVER_AVAILABLE},7,1};
        f15_owner_ticket ticket;
        auto r=f15_owner_push(&owner,15,&f,&d,&ticket);
        assert(!ticket.session && !r.display.bgra && r.display.clear);
        f.status.route_ms+=10; f.observed_ms+=10; f.status.priority_ms+=10;
        d.owner.route_ms+=10; d.owner.priority_ms+=10;
        r=f15_owner_push(&owner,25,&f,&d,&ticket);
        assert(ticket.session==id && !r.display.bgra);
        d.owner.route_ms=26; d.owner.priority_ms=27;
        r=f15_owner_take(&owner,27,&d,ticket);
        assert(r.display.event==F15_READ_BITMAP && r.display.bgra);
        assert(!std::memcmp(expected,r.display.bgra,sizeof expected));
        if (emit) assert(std::fwrite(expected, sizeof expected, 1, stdout) == 1);
        assert(f15_display_retire_at(&r,28,50)==1171);
        d.owner.priority=F15_MANEUVER_BMW;
        r=f15_owner_tick(&owner,29,&d);
        assert(r.display.event==F15_READ_FACTORY && !r.display.bgra && r.display.clear);
        ++checks;
    }
    if (emit) return std::fflush(stdout) == 0 ? 0 : 1;
    std::printf("Compact owner passed. %u full-surface matches, all distances 1 to 1500 m, handback after each.\n", checks);
}
