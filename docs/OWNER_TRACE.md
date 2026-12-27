# Offline check for an authorized semantic guidance owner

The C99 example replays a redacted event sequence through the public `f15_owner_*` API. It scores source reports separately from simulated display decisions. A turn carried from Dashboard into a hidden phase can match the expected label even without fresh background guidance. Inspect `local` on `phase=H` and `hidden_changes` on the last line. Review missed, wrong, unexpected and stale decisions separately. All evidence here is synthetic.

## Build and run

In the Mac source checkout, run `make check-owner-trace` to build the client and exercise generated cases. The same target builds a [separate C++ model](../tests/owner_model.cpp) that predicts queue, display and expiry outcomes from the public contract and compares them with the library. It permutes event order, advances each clock separately and inserts priority loss during queued or visible work. No comparison depends on internal owner storage or a specific pixel. These test programs and inputs are excluded from the Mac app and bench kit. There is no network, capture or vehicle component.

### Multiple interruptions during one run

The [trace suite](../tests/owner_trace.py) also tracks six interruptions in one process. It covers another display owner, BMW navigation, a warning, cancellation, disconnect and loss of permission. Each interruption is tested while a cue is visible, a new one is queued or a replacement has only one sample. The next session must stay blank until two fresh reports agree. Keeping the same label while hidden cannot count as a changed turn.

Required CI runs six rotations so every interruption occurs in each position. To check every order locally after `make check-owner-trace`, run the following command.

```sh
python3 -I -B tests/owner_trace.py build docs/OWNER_TRACE.md --all-handovers
```

The full run covers 720 orders, 5,040 generated sessions and 4,320 hidden changes. It also checks that a sequence without label changes, one with an incorrect reference and one missing a new session are rejected. The test supplies both the route and the permission events. It cannot establish that the car supplies these signals or preserves its own warnings.

### Extracted SDK

To check against the separately extracted SDK, copy `tests/owner_trace.c` and `tests/owner_trace.py` from the same source revision to a private working directory and run the next block there. Set `BENCH` to the verified matching Mac directory containing `libf15_carplay.a`, `f15_card.h`, `f15_provider.h` and the receiver reader and writer headers. A kit without `f15_owner_*` cannot run this check. Compile as C99 and link with the C++ driver.

```sh
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic-errors -I"$BENCH" -c owner_trace.c -o owner_trace.o
c++ owner_trace.o "$BENCH/libf15_carplay.a" -o owner_trace
./owner_trace --check-clocks
python3 -I -B owner_trace.py .
```

The timing check exercises the C99 header helpers and the linked SDK across a closed session and the 1,200 ms boundary. It reads no input and exits silently on success. The trace client accepts standard input only. This generated example includes a carried turn, a different hidden maneuver, expiry at 55 + 1,200 ms and a fresh pair after permission returns.

```sh
./owner_trace --require-hidden-change <<'TRACE'
1 D open -
10 D report UL120 1 9 UL120 1 5 6 8
20 D report UL120 1 19 UL120 1 15 16 18
24 D check UL120 1 23
40 H tick UL120 1 39
50 H report UR80 2 49 UR80 2 45 46 48
60 H report UR80 2 59 UR80 2 55 56 58
64 H check UR80 2 63
1255 H tick - 2 1254
1260 H warning -
1261 H open -
1270 H report UL120 1 1269 UL120 1 1265 1266 1268
1280 H report UL120 1 1279 UL120 1 1275 1276 1278
1284 H check UL120 1 1283
1290 F tick UL120 1 1289
1291 F disconnect -
TRACE
```

Expected results include `local=1` on D, `exact=1 delivered=0 local=0` on F and `exact=3`, `blank=1`, `local=2` and `expired=1` on H. Totals include two sessions, one warning, one disconnect and one changed hidden period. Changing only the reference at 64 ms to `UL80` makes H report one wrong display and zero wrong source reports.

## Prepare independent observations

Only an authorized provider with an independent route and display monitor can supply meaningful input. Have an independent reviewer label each source observation and each display decision before looking at program output. Use the actual maneuver kind, side and exact whole metres, or a verified expectation of blank. Preserve missing reports, phase changes, controls and idle periods. Neither the tested feed nor its renderer can supply its own ground truth. If a reference or permission is unknown, record the gap separately. Never silently substitute blank, a guessed status or a second copy of the previous report.

Use a single positive monotonic millisecond clock, translated by a common constant into 1–86,400,000. Preserve original ordering and elapsed time. Replace each step identifier with its positive ordinal within that session (1–65,535). Never include absolute dates, identifiers, coordinates, names, routes, images or protocol data. Keep inputs private and outside the project. Run `./owner_trace --require-hidden-change < "$REDACTED_TRACE"` locally, or `build/owner_trace --require-hidden-change < "$REDACTED_TRACE"` from the checkout. The program emits only three phase totals and one lifecycle total for a complete valid input.

```text
MS P open -
MS P report REF DSTEP DROUTE SAMPLE SSTEP SROUTE OBSERVED PRIORITY
MS P tick REF DSTEP DROUTE
MS P check REF DSTEP DROUTE
MS P STOP -
```

Use one ASCII space between fields, LF after every row, up to 128 characters per row before LF and 65,536 rows. Decimal integers have no signs or leading zeroes. `MS` never decreases.

- `P` is `D` for split Dashboard, `F` for full-screen Waze or `H` when Waze is hidden. Record a monitored `tick` at phase changes. A phase label grants no permission.
- `REF` is the independent expectation at `OBSERVED` for a report or at `MS` for a display check. `SAMPLE` is the original owner report. Use `L120`, `R120`, `UL120` or `UR120` with 1–1,500 metres. U-turn side follows the downward arrowhead. `-` means expected blank in REF or explicitly unavailable in SAMPLE.
- Every active row attests that Waze is guiding, permission is current and independent display priority is available **at MS**. `DSTEP` and `DROUTE` give the monitor's current step and original route observation time. Reports also attest producer permission and available priority at `PRIORITY`. Preserve `open time ≤ SROUTE ≤ OBSERVED ≤ PRIORITY ≤ MS` and `open time ≤ DROUTE ≤ MS`. All three source times advance for each new report, including after a monitor sees a new step first. A change of step withdraws the old picture and requires two new reports. Only a new session can reset the observation clocks. Preserve disagreement or replay for the SDK to reject.
- `report` offers one original sample. `tick` observes independently without consuming a ticket. `check` attempts the current queued ticket, otherwise it ticks. Taking requires a fresh route check after enqueue. Include actual timer checks even during silence. No check or heartbeat is invented.
- `STOP` is `cancel`, `end`, `disconnect`, `revoke`, `warning`, `bmw`, `occupied` or `error`. Use `occupied` when an independent observer reports another display owner, including a gauge or overlay sharing the same region. It yields immediately like a warning but has its own count. Unknown permission is a revocation. Record the event immediately. Every stop or SDK terminal rejection closes both endpoints. End there or use `open` on a newly authorized session and collect two fresh reports. A step change observed by `tick` clears prior work. A conflicting step during `check` with a ticket rejects the session.

## Read the scores

| Aggregate | Interpretation |
|---|---|
| `reports`, `unavailable`, `source_missing`, `source_wrong`, `source_stale` | Offers, explicitly unavailable samples, absent expected cues, incorrect nonblank samples and source routes already at least 1,200 ms old. Counts can overlap. |
| `first`, `changed`, `queued` | Accepted nonblank samples starting confirmation, changing an unexpired candidate, or yielding a ticket. An unavailable sample breaks confirmation. |
| `checks`, `expected`, `exact`, `missed`, `wrong` | Each tick or check counts once. Expected nonblank equals exact plus missed plus wrong. A missed cue includes required withholding while awaiting confirmation. |
| `blank`, `unexpected` | Correctly blank or showing a cue when blank was independently expected. These plus expected equal checks. |
| `delivered`, `local` | New SDK bitmap deliveries and the subset matching the independent reference after two matching, independently correct reports wholly within the same recorded phase. Exact can also count a retained turn. |
| `late_wake`, `stale`, `overdue_ms` | Next event after a required wake, intervals extending beyond a visible cue's exclusive deadline, and summed modelled overrun. Counted on the phase of the next row. No measurement of physical persistence. |
| `late_take`, `expired`, `rejected` | Attempted handoffs at or beyond the original deadline, SDK expiry events and unexpected terminal decisions. Monitor updates never extend a lease. |
| `hidden_changes` | Number of uninterrupted hidden periods with a changed, locally delivered cue after a still-current local foreground delivery on the same connection. At most one per period. An incorrect or unexpected foreground display disqualifies that delivery even if a later tick matches. Only a fresh, independently verified delivery can establish a new reference. |

The default check requires at least one local delivery in any phase. For a background test **always use `--require-hidden-change`**. This mode also requires at least one qualifying switch. Labels must differ by direction, maneuver type or distance. A different step number alone cannot prove a visible change. An unchanged, expired, missing or merely carried label, or a fresh connection without a current foreground reference, cannot demonstrate a change. Check each hidden interval separately if every switch must be assessed.

Exit 0 means the selected condition was met with no counted discrepancies, lateness or rejection. Exit 1 indicates findings or a missing qualification. Exit 2 indicates invalid input or a failed handoff invariant. Absent phases provide no evidence. The score uses the semantic label attached to a ticket only when the SDK publishes a timely bitmap. Pixel correctness, annotation provenance, continuous availability, physical timing, target compatibility and vehicle authority remain unverified.
