# ht_hanon_take.c

## Purpose
Headless CLI for listing MIDI devices and recording a Hanon MIDI take.

## Theory
The first PC4 product proof should be scriptable and transcript-friendly before
GUI complexity is introduced.

## Architecture Role
This executable adapts command-line options to `take_runner` and `midi_capture`
device listing. It does not own persistence or analysis policy.

## Implementation Contract
The command prints stable one-field-per-line summaries on stdout and diagnostics
on stderr. `--list` is separate from capture options.

## Ownership And Failure Modes
All output records are stack-owned. Runtime failures are surfaced through
nonzero exit codes and `ht_status_name` diagnostics.

## Test Strategy
CLI argument behavior is covered by build and smoke tests; take lifecycle
behavior is covered by `tests/test_take_runner.c`.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/ADR/ADR-0006-midi-ingress-for-captured-takes.md

Primary smoke path:

```sh
./build/ht_hanon_take --list
./build/ht_hanon_take --variant hanon-01-c --port alsa:<client>:<port> \
  --duration 20 --step-ms 1000 --start-on-first-note --db build/pc4-live.sqlite
```
