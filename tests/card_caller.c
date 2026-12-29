/* Installed headers only. No C++ runtime types on the public boundary. */
#include "f15_card.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#ifdef F15_EXPLICIT_ONLY
#include <stdio.h>
#include <string.h>
static int emit;
#endif

static f15_maneuver_session route;
static f15_display monitor;

/* Synthetic owner observations, entirely independent of the visible banner. */
static void maneuvers(f15_maneuver_direction direction, uint32_t distance_m) {
    f15_maneuver_sample f = {{91,3,200,202,1,1,F15_MANEUVER_AVAILABLE},
                             201,1,direction,distance_m};
    f15_provider_result r;
    f15_display_status status = {{91,3,200,204,1,1,F15_MANEUVER_AVAILABLE},7,1};
    f15_display_ticket ticket;
    assert(f15_display_open(&monitor,199,91,3,7));
    assert(f15_maneuver_open(&route,200,91,3));
    r = f15_maneuver_push(&route,203,&f);
    assert(r.display.event == F15_READ_NONE && !r.display.bgra && r.wake_ms == 1400);
    r = f15_display_offer(&monitor,204,&status,&route,&ticket);
    assert(r.display.clear && !ticket.route_ms && !ticket.session && !ticket.generation && !r.display.bgra);
    f.status.route_ms += 10;
    f.observed_ms += 10;
    f.status.priority_ms += 10;
    r = f15_maneuver_push(&route,213,&f);
    assert(r.display.event == F15_READ_BITMAP && r.display.bgra && r.display.expires_ms == 1410);
    status.owner.route_ms = 213;
    status.owner.priority_ms = 214;
    r = f15_display_offer(&monitor,214,&status,&route,&ticket);
    assert(ticket.route_ms == 210 && !r.display.bgra && r.wake_ms == 1410);
    assert(ticket.session == 91 && ticket.generation == 3 && ticket.destination == 7);
    status.owner.route_ms = 215;
    status.owner.priority_ms = 216;
    r = f15_display_take(&monitor,216,&status,ticket);
    assert(r.display.bgra && r.display.bgra != route.card.surface && r.wake_ms == 1410);
#ifdef F15_EXPLICIT_ONLY
    if (emit) assert(fwrite(r.display.bgra, F15_READ_BYTES, 1, stdout) == 1);
#endif
    f.status.priority = F15_MANEUVER_WARNING;
    r = f15_maneuver_tick(&route,217,&f.status);
    assert(r.display.event == F15_READ_YIELD && r.display.clear && !r.display.bgra);
    r = f15_maneuver_stop(&route,F15_READ_END);
    assert(r.display.event == F15_READ_CLOSED && r.display.clear);
    status.owner.priority = F15_MANEUVER_WARNING;
    r = f15_display_tick(&monitor,217,&status);
    assert(r.display.event == F15_READ_YIELD && r.display.clear && !r.wake_ms);
    assert(f15_display_stop(&monitor,F15_READ_END).display.event == F15_READ_CLOSED);
}

/* The C99 client must distinguish a new observation from a refresh on
   the same clock, including when linked without a video provider. */
static void clock_checks(void) {
    static f15_provider inactive;
    const uint64_t latest = (uint64_t)-1 - F15_RX_MAX_AGE_MS;
    const f15_card_frame next = {91,400,401,1,1,1,1440,540,5760};
    assert(!f15_provider_deadline(&inactive));
    assert(!f15_card_deadline(&route.card));
    assert(!f15_card_advances(&route.card,&next));
    assert(f15_rx_fresh(1600,next.captured_ms));
    assert(!f15_rx_fresh(1601,next.captured_ms));
    assert(f15_read_terminal(F15_READ_YIELD));
    assert(!f15_read_terminal(F15_READ_CLEAR));
    assert(f15_maneuver_open(&route,latest,91,3));
    assert(f15_maneuver_stop(&route,F15_READ_END).display.clear);
    assert(!f15_maneuver_open(&route,latest+1,91,3));
}

static void paired_owner(void) {
    static f15_owner owner;
    f15_owner_ticket ticket;
    f15_maneuver_sample f = {{101,8,110,112,1,1,F15_MANEUVER_AVAILABLE},
                             111,1,F15_MANEUVER_UTURN_LEFT,120};
    f15_display_status d = {{101,8,113,114,1,1,F15_MANEUVER_AVAILABLE},77,1};
    f15_provider_result r;
    assert(f15_owner_open(&owner,100,101,8,77));
    r = f15_owner_push(&owner,114,&f,&d,&ticket);
    assert(r.display.clear && !ticket.session && !r.display.bgra && r.wake_ms==1310);
    f.status.route_ms+=10;
    f.observed_ms+=10;
    f.status.priority_ms+=10;
    d.owner.route_ms+=10;
    d.owner.priority_ms+=10;
    r = f15_owner_push(&owner,124,&f,&d,&ticket);
    assert(r.display.event==F15_READ_NONE && !r.display.bgra && r.wake_ms==1320);
    assert(ticket.session==101 && ticket.generation==8 && ticket.display.destination==77);
    d.owner.route_ms=129;
    d.owner.priority_ms=130;
    r = f15_owner_take(&owner,130,&d,ticket);
    assert(r.display.bgra && r.display.event==F15_READ_BITMAP && r.display.expires_ms==1320);
    d.owner.priority=F15_MANEUVER_WARNING;
    r = f15_owner_tick(&owner,131,&d);
    assert(r.display.event==F15_READ_YIELD && r.display.clear && !r.display.bgra);
    assert(f15_owner_stop(&owner,F15_READ_END).display.event==F15_READ_CLOSED);
}

/* Cross the 32-bit boundary on both the identity and the clock. A callback
   from the wrong display can share every low word with a valid one. */
enum loss { wrong_destination, no_permission, bmw_guidance, expired };
static void stale_handoff(enum loss loss) {
    static f15_owner owner;
    const uint64_t high = (uint64_t)1 << 35;
    f15_owner_ticket ticket;
    f15_maneuver_sample f = {{91,3,high+1,high+3,1,1,F15_MANEUVER_AVAILABLE},
                             high+2,1,F15_MANEUVER_RIGHT,1500};
    f15_display_status d = {{91,3,high+4,high+5,1,1,F15_MANEUVER_AVAILABLE},high+7,1};
    f15_provider_result r;
    assert(f15_owner_open(&owner,high,91,3,high+7));
    r = f15_owner_push(&owner,high+5,&f,&d,&ticket);
    assert(r.display.clear && !ticket.session && r.wake_ms==high+1201);
    f.status.route_ms+=10;
    f.observed_ms+=10;
    f.status.priority_ms+=10;
    d.owner.route_ms+=10;
    d.owner.priority_ms+=10;
    r = f15_owner_push(&owner,high+15,&f,&d,&ticket);
    assert(!r.display.bgra && ticket.session && r.wake_ms==high+1211);
    d.owner.route_ms=high+16;
    d.owner.priority_ms=high+17;
    if (loss==wrong_destination) d.destination=7;
    if (loss==no_permission) d.owner.permitted=0;
    if (loss==bmw_guidance) d.owner.priority=F15_MANEUVER_BMW;
    if (loss==expired) {
        d.owner.route_ms=high+1210;
        d.owner.priority_ms=high+1211; /* exact source deadline */
    }
    r = f15_owner_take(&owner,d.owner.priority_ms,&d,ticket);
    assert(r.display.event==(loss==bmw_guidance ? F15_READ_FACTORY : F15_READ_REVOKED));
    assert(r.display.clear && !r.display.bgra && !r.wake_ms && !r.display.expires_ms);
    d.destination=high+7;
    d.owner.permitted=1;
    d.owner.priority=F15_MANEUVER_AVAILABLE;
    r = f15_owner_take(&owner,d.owner.priority_ms,&d,ticket);
    assert(r.display.event==F15_READ_CLOSED && r.display.clear && !r.display.bgra);
}

#ifdef F15_EXPLICIT_ONLY
int main(int argc, char **argv) {
    if (argc != 1) {
        const f15_maneuver_direction directions[] = {
            F15_MANEUVER_LEFT, F15_MANEUVER_RIGHT, F15_MANEUVER_UTURN_LEFT, F15_MANEUVER_UTURN_RIGHT
        };
        if (argc != 2 || strcmp(argv[1], "--emit-bgra") != 0) return 2;
        emit = 1;
        for (unsigned i = 0; i < 4; ++i)
            for (unsigned m = 1; m <= 1500; ++m)
                maneuvers(directions[i], m);
        return fflush(stdout) == 0 ? 0 : 1;
    }
#else
int main(void) {
    static f15_card card;
    static unsigned char blank[F15_CARD_HEIGHT * F15_CARD_STRIDE];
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
#endif
    maneuvers(F15_MANEUVER_LEFT,1);
    maneuvers(F15_MANEUVER_RIGHT,40);
    maneuvers(F15_MANEUVER_UTURN_LEFT,120);
    maneuvers(F15_MANEUVER_UTURN_RIGHT,120);
    clock_checks();
    paired_owner();
    stale_handoff(wrong_destination);
    stale_handoff(no_permission);
    stale_handoff(bmw_guidance);
    stale_handoff(expired);
    return 0;
}
