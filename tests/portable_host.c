#include "provider_layout.h"

#ifdef F15_PORTABLE_UPDATE_ONLY
/* The old two-argument selector is private. Exercise the same interruption,
   race and rollback fixtures through the production confirmed selector. */
static int select_for_test(const f15_update_host *host, const f15_update_plan *plan) {
    f15_update_confirmation confirmation;
    return f15_update_select_confirmed(host, plan, &confirmation);
}
#define f15_update_select select_for_test
#include "update.c"
#else
/* Linux-only caller for the actual shared library. Reuse the generated
   semantic and 1280 x 200 fixtures, including their two-slot display. */
#define main dispatch_suite
#include "dispatch.c"
#undef main
#include <dlfcn.h>
#include <unistd.h>

/* A route can end while the display owner is preparing a replacement.
   Both slots must be withdrawn, even if a late present follows Stop. */
static void withdraw(uint32_t source) {
    for (unsigned i = 0; i < 7; ++i) {
        visible(source);
        assert(push(610, 40).queued && tick(615).event == F15_READ_READY);
        const f15_background_ticket late = hidden.ticket;
        f15_background_watch *w = &observation.watch;
        if (i <= 2) w->display.owner.waze_guiding = 0;
        if (i == 3) w->bmw.regions.speed.right = 1;   /* guidance overlap */
        if (i == 4) w->bmw.regions.signs.top = 29;
        if (i == 5) w->bmw.pictures[1] = w->bmw.pictures[0];
        if (i == 0) ended(tick(618), F15_READ_REVOKED);
        else if (i == 1) ended(push(618, 40), F15_READ_REVOKED);
        else if (i == 6) ended(f15_dispatch_stop(&app, F15_READ_END), F15_READ_END);
        else ended(show(618), F15_READ_REVOKED);
        assert(f15_dispatch_present(&app, late).event == F15_READ_CLOSED);
        assert(copies == 2 && shows == 1 && retires == 2);
    }
}

int main(void) {
    assert(geteuid() == 65534 && getegid() == 65534);
    /* A static replacement, or a library loaded only by this check, fails. */
    void *handle = dlopen("libf15_guidance.so.1", RTLD_NOW | RTLD_NOLOAD);
    assert(handle && dlclose(handle) == 0);
    assert(dispatch_suite() == 0);
    withdraw(F15_BG_MANEUVER);
    withdraw(F15_BG_INSTRUCTION);
    return 0;
}
#endif
