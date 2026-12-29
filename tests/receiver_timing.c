/* Send controlled results to the installed secondary test client. No real
   pipe, decoder, clock adjustment or sleep is needed to trigger a failure. */
#define main f15_synthetic_client
#include <receiver_check.c>
#undef main

int main(int argc, char **argv) {
    f15_provider_result result;
    static uint8_t surface[F15_READ_BYTES];
    size_t x, y;
    if (argc != 2 || FAIL_WAKE != 22 || FAIL_REFRESH != 23) return 1;
    for (unsigned i = 0; i < 6; ++i) {
        static const char *labels[] = {"eof","pipe","frame-eof","frame-io","finish-eof","finish-io"};
        if (!strcmp(argv[1], labels[i])) {
            phase = i < 2 ? PLANNED : i < 4 ? READY : NEXT_TURN;
            finishing = i >= 4;
            check(0, i % 2 ? FAIL_IO : FAIL_EOF);
        }
    }
    /* The pacing tick is past. A pending reply must still check the
       session timer before attempting any I/O. Only a complete and
       unexpired first turn allows the next conversion to proceed. */
    if (!strcmp(argv[1], "pending-reply") || !strcmp(argv[1], "complete-reply") ||
        !strcmp(argv[1], "missing-picture") || !strcmp(argv[1], "expired-picture")) {
        phase = !strcmp(argv[1], "pending-reply") ? READY : FIRST_TURN;
        visible_until = !strcmp(argv[1], "complete-reply") ? UINT64_MAX : 0;
        if (!strcmp(argv[1], "expired-picture")) visible_until = now_ms();
        limit = phase == READY ? 0 : UINT64_MAX;
        before_stream_blank(0);
        return 0;
    }
    memset(&result, 0, sizeof result);
    if (!strcmp(argv[1], "expiry")) result.display.event = F15_READ_EXPIRED;
    else if (!strcmp(argv[1], "dropped")) result.display.event = F15_READ_DROPPED;
    else if (!strcmp(argv[1], "revoked")) result.display.event = F15_READ_REVOKED;
    else if (!strcmp(argv[1], "visibility")) {
        result.display.event = F15_READ_NONE;
        result.display.expires_ms = 1;
    } else {
        /* Present the expected mask but use a past deadline. Disagreement
           must fail before verification, agreement must still fail after. */
        for (y = 10; y < 22; ++y) {
            for (x = 0; x < F15_READ_WIDTH; ++x) {
                if ((x >= 29 && x < 37) || (x >= 91 && x < 97) || (x >= 104 && x < 109))
                    memset(surface + (y * F15_READ_WIDTH + x) * 4, 255, 4);
            }
        }
        compressed = 1;
        phase = READY;
        expected_expiry = now_ms();
        result.display.event = F15_READ_BITMAP;
        result.display.bgra = surface;
        result.display.expires_ms = expected_expiry;
        if (!strcmp(argv[1], "wrong-deadline")) ++result.display.expires_ms;
        else if (strcmp(argv[1], "late-check")) return 1;
    }
    accept_result(result);
    return 2;  /* Each case must have stopped with the corresponding code. */
}
