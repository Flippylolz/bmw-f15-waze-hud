/* C test boundary between the pinned C++98 fake menu and a C++14 replay.
 * No SDK classes, pixel pointers or provider callbacks cross the boundary. */
#ifndef F15_TEST_DECK_ROUTE_H
#define F15_TEST_DECK_ROUTE_H
#include <stdint.h>

struct deck_route;
enum deck_input {
  DECK_OBSERVE, DECK_START, DECK_FIRST, DECK_IDLE, DECK_EXPIRE, DECK_NEXT, DECK_FACTORY, DECK_LATE
};
struct deck_counts {
  unsigned opens, starts, readbacks, pictures, releases, ends, closes;
  uint32_t colour;
};

#ifdef __cplusplus
extern "C" {
#endif
void deck_replay(struct deck_route *route);
void deck_guidance_replay(struct deck_route *route);
uint64_t deck_guidance_expires_ms(const struct deck_route *route, uint64_t now);
struct deck_counts deck_step(struct deck_route *route, uint64_t now, enum deck_input input);
#ifdef __cplusplus
}
#endif
#endif
