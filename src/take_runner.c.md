# take_runner.c

## Purpose
Implements the shared MIDI take lifecycle used by headless capture and the GUI.

## Theory
A product take is more than raw MIDI polling: it needs stable session evidence,
an analysis-ready time base, and a compact summary for review surfaces.

## Architecture Role
This module coordinates MIDI capture, SQLite persistence, catalog/overlay
loading, and post-session analysis without depending on CLI or SDL code.

## Implementation Contract
The implementation buffers captured events until the take ends, chooses the
first scorable note-on as the analysis origin, persists normalized timestamps,
and then runs post-session analysis with the requested step duration.

## Ownership And Failure Modes
Temporary event buffers are module-owned. Controller-only takes preserve events
and report no scorable notes instead of inventing analysis.

## Test Strategy
`tests/test_take_runner.c` covers recorded-event normalization and session status
outcomes without live hardware.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/DATA_MODEL.md
- docs/ADR/ADR-0006-midi-ingress-for-captured-takes.md
