/* Simulated delay before a host accepts the prepared picture. The display
   service must still enforce the original deadline after acceptance. */
#define main f15_dispatch_example
#include "dispatch.c"
#undef main
#include <stdio.h>

static void prepare(unsigned layout) {
    /* Direct report, dark card, centered black card. */
    const uint32_t type = layout ? F15_BG_INSTRUCTION : F15_BG_MANEUVER;
    const uint32_t arrow = F15_MANEUVER_RIGHT;
    reset(type);
    assert(f15_dispatch_open(&app, &pilot, &request, &host) && spent);
    assert(submit(10, arrow, 40, layout == 2, arrow, 40).event == F15_READ_CLEAR);
    assert(submit(310, arrow, 40, layout == 2, arrow, 40).queued);
    assert(tick(312).event == F15_READ_READY && copies == 1 && !shows);
    assert(hidden.expires_ms == 1506 && hidden.ticket.revision == 410);
}

static void finish_after_stop(f15_background_ticket ticket, uint64_t late) {
    const int prior = shows, retired = retires;
    clock_at(late);
    assert(f15_dispatch_present(&app, ticket).event == F15_READ_CLOSED);
    assert(shows == prior && retires == retired);
    assert(!shown.ticket.revision && !hidden.ticket.revision);
}

static int advance_delay(unsigned layout, unsigned delay) {
    const uint64_t t = 313u + delay;
    prepare(layout);
    const f15_background_ticket pending = hidden.ticket;
    f15_dispatch_result r = show(t);
    if (t < 1506) {
        assert(r.event == F15_READ_BITMAP && shows == 1 && shown.distance_m == 40);
        assert(r.visible_until == 1506 && r.wake_ms == 1506);
        assert(tick(1506).event == F15_READ_EXPIRED && retires == 1);
        assert(!shown.ticket.revision && !hidden.ticket.revision);
        ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
    } else {
        ended(r, F15_READ_REVOKED);
        assert(!shows && retires == 1);
    }
    finish_after_stop(pending, t + 5000);
    return shows;
}

static void revoked(unsigned layout, unsigned delay, unsigned veto) {
    const uint64_t t = 313u + delay;
    prepare(layout);
    const f15_background_ticket pending = hidden.ticket;
    f15_background_watch *w = &observation.watch;
    uint32_t expected = F15_READ_REVOKED;
    switch (veto) {
      case 0: w->bmw.speed = 0; break;
      case 1: w->bmw.signs = 0; break;
      case 2: w->display.owner.waze_guiding = 0; break;
      case 3: w->display.owner.priority = F15_MANEUVER_BMW; expected = F15_READ_FACTORY; break;
      case 4: w->display.owner.priority = F15_MANEUVER_WARNING; expected = F15_READ_YIELD; break;
      case 5: observation.camera_idle = 0; expected = F15_READ_YIELD; break;
      case 6: observation.media_idle = 0; expected = F15_READ_YIELD; break;
      case 7: ++w->display.step; break;
      case 8: ++w->bmw.pictures[1].identity; break;
      case 9:
        ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
        finish_after_stop(pending, t);
        assert(!shows && retires == 1);
        return;
      default: assert(0);
    }
    ended(show(t), expected);
    assert(!shows && retires == 1);
    finish_after_stop(pending, t + 5000);
}

int main(int argc, char **argv) {
    /* The test observation expires at 1506 ms. The earliest submission
       is 313 ms. Check both sides of that exclusive boundary. */
    static const unsigned delays[] = {
        0, 1, 100, 299, 300, 500, 1100, 1192, 1193, 1194,
        1200, 1999, 2500, 2999, 3000, 3500, 3999, 4000, 4001, 3600000
    };
    const unsigned count = sizeof delays / sizeof *delays;
    const int sweep = argc == 2 && !strcmp(argv[1], "--sweep");
    if (argc != 1 && !sweep) return 2;
    unsigned submitted = 0, expired = 0, vetoes = 0;
    for (unsigned layout = 0; layout < 3; ++layout) {
        const unsigned n = sweep ? 4001 : count;
        for (unsigned i = 0; i < n; ++i) {
            if (advance_delay(layout, sweep ? i : delays[i])) ++submitted;
            else ++expired;
        }
        for (unsigned i = 0; i < count; ++i) {
            for (unsigned j = 0; j < 10; ++j) {
                revoked(layout, delays[i], j);
                ++vetoes;
            }
        }
    }
    assert(submitted == 3u * (sweep ? 1193u : 8u));
    assert(expired == 3u * (sweep ? 2808u : count - 8u));
    assert(vetoes == 600);
    printf("Dispatch delay passed. Timely %u, expired %u, vetoes %u. No late presentations.\n",
           submitted, expired, vetoes);
    return 0;
}
