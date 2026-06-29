# test_practice_state.c

## Purpose
Tests the SDL-independent practice UI state model.

## Theory
The GUI flow should be validated without opening a window or requiring a MIDI
device.

## Architecture Role
This is the focused unit test for `practice_state`.

## Implementation Contract
The test covers browse, armed, capturing, review, and advice-running transitions
with fake take and advice results.

## Ownership And Failure Modes
All state is stack-owned; rejected transitions are asserted through status
returns.

## Test Strategy
Run through CTest as `ht_test_practice_state`.

## Spec Links
- docs/UI_CONCEPT.md
- docs/LOCAL_SPEC.md
