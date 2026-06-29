# take_runner.h

## Purpose
Declares the reusable take-runner boundary for MIDI practice takes.

## Theory
Capture, persistence, timestamp normalization, and analysis should be one shared
application service instead of duplicated by CLI and GUI entrypoints.

## Architecture Role
This header sits above `midi_capture`, `sqlite_store`, and
`performance_analysis` while staying independent of SDL and terminal UI.

## Implementation Contract
Live capture uses `ht_take_run_live`. Hardware-free tests and fixture replay use
`ht_take_run_recorded`, which applies the same first-note normalization and
analysis path to caller-provided raw event records.

## Ownership And Failure Modes
All strings are copied into fixed transfer records. Callers own option and
summary storage. Capture and analysis failures are returned as `ht_status`
values while persisted session status records preserve degraded outcomes.

## Test Strategy
`tests/test_take_runner.c` covers timestamp normalization, controller pre-roll,
and no-scorable-note evidence.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/DATA_MODEL.md
- docs/ADR/ADR-0006-midi-ingress-for-captured-takes.md
