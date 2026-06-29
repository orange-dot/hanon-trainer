# practice_state.h

## Purpose
Declares the SDL-independent practice UI state model.

## Theory
GUI state transitions should be tested without relying on SDL event-loop timing
or live hardware.

## Architecture Role
This header defines the small product-flow model consumed by the SDL practice
shell.

## Implementation Contract
The model records the active variant, armed MIDI device, last take summary, and
advice status. Transitions reject invalid ordering such as starting capture
without an armed device.

## Ownership And Failure Modes
The caller owns the state record. Inputs are copied into fixed-size fields and
oversized identifiers return `HT_ERR_BUFFER_TOO_SMALL`.

## Test Strategy
`tests/test_practice_state.c` covers browse, armed, capturing, review, and
advice-running transitions.

## Spec Links
- docs/UI_CONCEPT.md
- docs/LOCAL_SPEC.md
