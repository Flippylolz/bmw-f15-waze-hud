/* Installed headers only. No C++ runtime types on the public boundary. */
#include "f15_card.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

static f15_card card;
static f15_maneuver_session route;
static unsigned char blank[F15_CARD_HEIGHT * F15_CARD_STRIDE];

/* Synthetic owner observations, entirely independent of the visible banner. */
static void maneuvers(void) {
    f15_maneuver_sample f = {{91,3,200,202,1,1,F15_MANEUVER_AVAILABLE},
                             201,1,F15_MANEUVER_RIGHT,40};
    f15_provider_result r;
    assert(f15_maneuver_open(&route,200,91,3));
    r = f15_maneuver_push(&route,203,&f);
    assert(r.display.event == F15_READ_NONE && !r.display.bgra && r.wake_ms == 1400);
    f.status.route_ms += 10;
    f.observed_ms += 10;
    f.status.priority_ms += 10;
    r = f15_maneuver_push(&route,213,&f);
    assert(r.display.event == F15_READ_BITMAP && r.display.bgra && r.display.expires_ms == 1410);
    f.status.priority = F15_MANEUVER_WARNING;
    r = f15_maneuver_tick(&route,214,&f.status);
    assert(r.display.event == F15_READ_YIELD && r.display.clear && !r.display.bgra);
    r = f15_maneuver_stop(&route,F15_READ_END);
    assert(r.display.event == F15_READ_CLOSED && r.display.clear);
}

int main(void) {
    const f15_card_frame f = {91,100,102,1,1,1,1440,540,5760};
    f15_provider_result r;
    assert(f15_card_open(&card,91));
    r = f15_card_push(&card,110,&f,blank,sizeof blank);
    assert(r.display.event == F15_READ_CLEAR && r.display.clear && !r.display.bgra);
    assert(!f15_card_deadline(&card));
    r = f15_card_tick(&card,115);
    assert(r.display.event == F15_READ_NONE && !r.wake_ms);
    r = f15_card_stop(&card,F15_READ_FACTORY);
    assert(f15_read_terminal(r.display.event) && r.display.clear);
    maneuvers();
    return 0;
}
