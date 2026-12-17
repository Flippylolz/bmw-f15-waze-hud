/* Host-only test replacement. No DSI, UDP or network fallback is linked. */
#include <stdlib.h>
struct most_link;
struct most_link *most_link_default(void) { abort(); }
