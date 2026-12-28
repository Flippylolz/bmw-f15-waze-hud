# One supervised background trial

The safe default is factory control. A supported host can use `f15_pilot_open` in `src/f15_pilot.h` to open **one** background subscription after an explicit operator request. There is no automatic start, resume, retry or rearm. The portable code cannot prevent a head-unit boot loop. It has no supervisor, persistent storage, installer or control over system startup.

## Host contract

Keep the optional component out of factory startup. The independent supervisor must already be running, able to cancel the trial and able to restore factory control if the client hangs. If those guarantees are unavailable, leave the feature off. Never load untrusted code to ask it to verify itself.

Pass zeroed, fixed-address `f15_background` storage, the trusted host callbacks and a request. Supply a fresh nonzero trial, session, generation, destination, binding and verified display layout identity, the authorized source kind and the 32 SHA-256 bytes of the approved package. The identities and digest are public values. The host must authenticate them independently. A source ZIP checksum alone cannot identify the running code.

The guard snapshots the request and calls these operations in order. Only a return value of exactly 1 succeeds.

1. `verify` checks the live manual authorization against the exact request and the authenticated package actually selected for the trial. Keep that package fixed through use. A prior approval or a request supplied by the client alone is insufficient.
2. `consume` rechecks the authorization under exclusive control. Atomically change the matching unused trial to spent and durably commit its full scope and a fresh nonzero receipt. Only the winner gets that receipt. Reject stale, missing, corrupted or uncertain state. Other callers and restarts must see the trial as spent after commit.
3. `confirm` independently reads the committed record for this caller, verifies its integrity and continued supervision, and supplies current nonzero monotonic milliseconds. The guard checks every field and the winning receipt before calling `f15_background_open`. The lower-level open has no trial policy. Use only the guarded entry point in a supervised host.

Serialize callbacks and session operations. Keep the host context alive. No callback may start the optional component or reenter the session. If the live request ends before commit, the host must invalidate it. If execution stops at any point after commit, the trial remains spent even if no picture appeared. A new trial needs separate operator approval and fresh identities.

On zero, immediately clear optional output and return control to the factory display. A duplicate attempt also closes a live subscription. On success, the host must still monitor supervision, expiry, route and display ownership independently. Stop on any loss of authority. Always give BMW navigation and warnings priority. A clean stop never restores a trial.

### Keep the BMW display intact

The supervisor must independently confirm that the optional guidance area, the BMW speed readout and the full BMW road sign area are separate, including all margins and clears. Reserve the sign area even when no sign is due. Refresh both `watch.target` and `watch.bmw` at each input, timer and handoff. Require a live monitor through presentation and withdrawal. On any loss of these guarantees, retire only this trial's guidance, including queued work. Never clear a shared surface. Physical preservation, timing and independent withdrawal are required bench checks.

## Offline check

Run `make check-background` in the checkout or the extracted kit. The in-memory supervisor in `tests/background.c` exercises both source kinds, invalid requests, mismatched records, lost acknowledgements, duplicate starts, simulated client loss and normal shutdown. Each scenario starts with a separate synthetic authorization. The fixture cannot establish persistent atomicity, package authenticity, power-loss behavior or recovery on a target.
