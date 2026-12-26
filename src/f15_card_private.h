/* Private to the card and paired display implementations. */
#ifndef F15_CARD_PRIVATE_H
#define F15_CARD_PRIVATE_H
#include "f15_card.h"
#include <string.h>

/* Retire the candidate and any borrowed pixels. Preserve the session,
   clock and latest original observation times, even on a new step. */
static inline void f15_forget_card(f15_card *s) {
    s->deadline_ms = 0;
    s->direction = s->unit = s->layout = s->showing = 0;
    memset(s->digits, 0, sizeof s->digits);
    memset(s->surface, 0, sizeof s->surface);
}

#endif
