# test_take_runner.c

## Purpose
Focused tests for the shared take-runner lifecycle.

## Theory
PC4 acceptance needs hardware-free regression coverage for dense controller
input and first-note timestamp normalization.

## Architecture Role
This test exercises `take_runner`, SQLite persistence, and performance analysis
through recorded MIDI events.

## Implementation Contract
The test verifies that controller pre-roll is preserved with negative normalized
timestamps, that the first scorable note becomes time zero, that note-on velocity
zero does not become the origin, and that a controller-only take stores evidence
while reporting no scorable notes.

## Ownership And Failure Modes
Temporary SQLite files are created in the test working directory and removed at
the end of each case.

## Test Strategy
Run through CTest as `ht_test_take_runner`.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/DATA_MODEL.md
- docs/ADR/ADR-0006-midi-ingress-for-captured-takes.md
