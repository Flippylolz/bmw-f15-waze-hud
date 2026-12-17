# Change log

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
