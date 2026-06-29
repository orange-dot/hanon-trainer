# practice_state.c

## Purpose
Implements the small practice UI state machine.

## Theory
The practice shell should adapt user input to a deterministic model rather than
embedding product rules in rendering code.

## Architecture Role
This module has no SDL, MIDI backend, or persistence dependency. It sits between
the GUI adapter and the capture/advice services.

## Implementation Contract
The module accepts only domain-level events: arm device, start/stop take, finish
take, start advice, and finish advice.

## Ownership And Failure Modes
The caller owns the state record. Invalid transitions return
`HT_ERR_INVALID_ARG` and leave the model in its prior valid state.

## Test Strategy
`tests/test_practice_state.c` exercises normal and rejected transitions.

## Spec Links
- docs/UI_CONCEPT.md
- docs/LOCAL_SPEC.md
