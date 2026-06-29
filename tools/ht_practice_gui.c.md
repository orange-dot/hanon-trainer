# ht_practice_gui.c

## Purpose
First SDL practice shell for the PC4/Hanon capture flow.

## Theory
The GUI should present the same capture/analyze path proven by the headless CLI
instead of creating a separate runtime workflow.

## Architecture Role
This executable adapts SDL input/rendering to `practice_state`, `take_runner`,
`score_renderer`, and the advice orchestrator.

## Implementation Contract
The window opens to a score-first practice screen, shows the armed MIDI device
and step duration, starts/stops capture through `take_runner`, shows the last
local analysis summary, and exposes an explicit Generate Advice action.

## Ownership And Failure Modes
Capture work runs on an SDL thread with a cancellation flag. Codex failures are
shown as advice status/text while local analysis remains visible.

## Test Strategy
State transitions are covered by `tests/test_practice_state.c`; capture and
advice services have focused tests outside the SDL loop.

## Spec Links
- docs/UI_CONCEPT.md
- docs/LOCAL_SPEC.md
- docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md
