/* Installed headers only. No C++ runtime types on the public boundary. */
#include "f15_card.h"
#include <assert.h>

static f15_card card;
static unsigned char blank[F15_CARD_HEIGHT * F15_CARD_STRIDE];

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
    return 0;
}
