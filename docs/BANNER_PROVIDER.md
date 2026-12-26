# Feed visible Waze turns to the Mac receiver

The [banner provider](../src/f15_banner_provider.h) connects a **trusted local application** to the [continuous Waze receiver](BANNER_STREAM.md). It handles one observation at a time, removes row padding and tracks replies, withdrawals and deadlines. The application supplies the original pictures, independent route evidence, clock, private pipes and display.

The provider cannot infer permission, Waze guidance or BMW priority from a picture. A window preview or recording alone cannot qualify. Leave ENET disconnected. No code in this interface communicates with a phone, vehicle or network.

## Try it with generated pictures

From a reviewed checkout on a developer Mac, run the following.

```sh
make -j 4 build/banner_provider
build/banner_provider
make -j 4 receiver-test
```

The [C99 and C++98 caller tests](../tests/banner_provider.c) check fragmented writes and replies, delayed messages, padded input, incorrect deadlines and interruption. The [pipe test](../tests/banner_owner_session.cpp) sends synthetic observations through a separate receiver process and checks the returned pixels and read-only menu status. These tests establish desktop behavior only.

## Connect a source

Include `f15_banner_provider.h` and link `libf15_carplay.a` from the [format 6 Mac kit](BENCH_INSTALL.md). Allocate one `f15_banner_provider` in heap or static storage, about 3.3 MiB. Keep it at a fixed address. Serialize all operations. Borrowed outputs last only until the next operation. Use fresh, nonblocking private pipes for each route.

1. Start with a blank preview. Confirm the Waze distance setting independently. Launch one [supervised receiver](BANNER_STREAM.md#integrate-a-local-application) with `--banner-metric` or `--banner-imperial`. Call `f15_banner_provider_open_units` with storage, the current time, a new nonzero session identifier and the corresponding `F15_CARD_METRIC` or `F15_CARD_IMPERIAL` value. Forward the entire announcement to `f15_banner_provider_read`. It may arrive in fragments. Wait for `F15_READ_READY`.
2. Use the same local `CLOCK_MONOTONIC` millisecond epoch throughout. When `f15_banner_provider_ready` is true, call `f15_banner_provider_frame` with a fresh `f15_card_frame` and its BGRX pixels. Supply a 1440 × 540 picture and exactly 540 rows of 5,760 to 65,536 bytes each. Each new route observation must come after the preceding capture. The provider copies the first 5,760 bytes of each row. Release the original buffer after the call.
3. Each picture requires explicit active Waze guidance, visibility and permission. Preserve the true route observation and capture times. Observe the route at or after this stream’s Ready time. Capture must follow or equal that observation. After the first picture, require the next route observation strictly after the previous capture. Never retime an old image or queue a second one while waiting for a reply.
4. Read even while writing. For each read, advance by `display.consumed` and pass any remaining bytes to a new call with a fresh clock before submitting another frame. Only a complete `clear` or `bitmap` reply frees the current slot. An asynchronous `expired` notice withdraws the previous result. It never grants another slot.
5. Before each write, call `f15_banner_provider_read(state, now, NULL, 0)`. Send at most `length` bytes from `output` and report each positive write with `f15_banner_provider_sent`. On temporary backpressure, keep draining replies and checking the clock. Zero write progress is never a successful send.

The wire protocol has no per-picture sequence number. The provider rejects unsolicited replies, premature expiry notices and bitmaps with the wrong deadline. A `clear` reply carries no timestamp. A duplicate arriving after a later complete write can look like its reply. Only the legacy unfiltered diagnostics allow repeated route timestamps and shared bitmap deadlines. Use one trusted receiver on dedicated ordered pipes and discard the session on any delivery uncertainty.

Recompile the caller against the matching kit. A mismatched greeting closes the stream. `f15_banner_provider_open` and `--banner` remain paired only for old diagnostic fixtures. Never retry a failed negotiation with weaker checks. If Waze changes units, withdraw and begin a new session after checking its setting again.

## Withdraw promptly

Apply **every** result, including write progress. Honor `display.clear` first. Only `F15_READ_BITMAP` publishes a new 286 × 150 image. Recheck `display.expires_ms` immediately before showing it. The optional [My Vehicle adapter](BANNER_STREAM.md#my-vehicle-status) accepts the same result.

- Tick with an empty read by `wake_ms`, even during a stall. Keep an independent display timer. At the exclusive deadline, remove the old image even if the application has stopped responding.
- The route observation expires after 1,200 ms. A partial write or missing reply cannot extend it. Confirmation requires that the previous observation was still fresh at the next complete write. Startup and inter-picture gaps are limited to 3,000 ms. The receiver has its own timers and can close earlier.
- On cancellation, BMW priority, competing guidance or revoked permission, blank immediately. Call `f15_banner_provider_finish` with `F15_READ_END`, `F15_READ_FACTORY`, `F15_READ_YIELD` or `F15_READ_REVOKED`. At a clean boundary, send its terminal record and drain any prior reply without displaying it. Before Ready or midway through a write the session retires immediately.
- On EOF, I/O failure or loss of authority, use `f15_banner_provider_abort`. On **any** terminal result, discard unread bytes, close both pipes and reap the receiver. A local timeout or interruption is never proof of a successful remote handback.
