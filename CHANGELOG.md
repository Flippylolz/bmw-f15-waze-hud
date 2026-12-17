# Change log

## Required change scanning · 2026-12-17

- Added four CodeQL security analyses and [a mandatory change scan](docs/VERIFICATION.md#change-scan) for PRs. Missing reports, findings and skipped scans fail the gate.
- Bound automatic refreshes to the expected GitHub repository, bot, protected base, workflow ID and exact tested commit. Added independent tree reconstruction on a read-only runner. Labels are ignored.
- Added tests for forged labels and identities, extra files, changed file modes and changed heads. Replaced regex-based script extraction with an HTML parser and restricted file creation in the simulator.

## Upstream release checks · 2026-12-17

- Added [daily release checks](docs/UPSTREAMS.md) for all three selected projects, with CarPlay kept on its existing beta channel.
- Added clean-update PRs, explicit CI dispatch, exact-commit merge checks and rejection tests for changed protected files, patches, author, base, head and CI status.

## Player callbacks and verification · 2026-12-17

- Added the decoded secondary-picture consumer, separate plane checks, stream selection, backpressure, stale-frame handling and factory handoff. A stale duplicate no longer clears a newer turn.
- Added layout and ownership rechecks before showing a pending card. The F15 simulation discards state when ownership changes.
- Added 50-frame H.264 replay on macOS, failure injection, sanitizer builds, coverage reports and the [100% CI gate](docs/VERIFICATION.md#coverage-gate).
- Added a [private backup and recovery checklist](docs/BACKUPS.md) for future work.

## Integration status · 2026-12-17

- Added feature-by-feature status labels and [vehicle acceptance criteria](docs/VEHICLE_FEATURES.md) for Waze, the three flap modes, the full supported bootmod3 suite and engine-code reading and clearing.
- Separated tested local behaviours from upstream capabilities and planned work. No vehicle changes are included.

## Initial offline prototype · 2026-12-17

- Added the explicit `bmw-f15-6wa` windshield profile and a patch against clusterhud-service v0.5.17. Generic 6WA behaviour stays separate.
- Added a CarPlay layout plan, software I420 conversion, a padded BGRA path and a centre crop from 288 × 150 to 286 × 150.
- Integrated the upstream Waze bar mask with checks for ambiguous dark regions, low foreground content and invalid buffers.
- Added a session clock, stale-card withdrawal, cancellation, ownership checks and a host adapter using clusterhud bitmap structures.
- Added an independent fixed-width ABGR encoder, complete-image staging, simulated reply checks, alternating surfaces and restoration of the guidance frame.
- Added a single-frame converter, five synthetic fixtures, an interactive offline preview and a reproducible PNG pipeline.
- Added encoder cross-checks, synthetic endpoint failures, host-only build guards, source provenance and patch verification.

See the [feature guide](docs/FEATURES.md) for behaviour and the [verification report](docs/VERIFICATION.md) for limits. This version contains no software for installation in a car.
