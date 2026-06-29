# PC4 Headless Live Smoke - 2026-04-29

This note records the first live PC4 headless capture smoke for the
`hanon-trainer` PC4 take-runner work.

## Environment

- Branch: `feature/hanon-pc4-headless-take`
- MIDI path: Kurzweil PC4 -> mioXM -> Linux ALSA sequencer
- Hanon device id: `alsa:16:0`
- ALSA name: `mioXM - mioXM DIN 1`
- Tool: `./build/ht_hanon_take`
- Variant: `hanon-01-c`

Device listing confirmed the expected host selector:

```text
device_id       name                    default
alsa:16:0       mioXM - mioXM DIN 1      no
alsa:20:0       AG06/AG03 - AG06/AG03 MIDI 1 no
```

The sandboxed path could not open `/dev/snd/seq`; the live proof used escalated
host ALSA access.

## Pre-Take Port Check

Before the clean take, `ht_midi_probe` was used to verify whether the PC4 port
was quiet:

```sh
./build/ht_midi_probe --port alsa:16:0 --duration 5 --format tsv
```

The first probe still saw an arpeggiated note stream. After resetting the PC4,
the port still emitted a short init/control burst:

```text
CC7 volume, CC10 pan, CC0/CC32 bank select, program change, CC64 sustain=0
```

No note stream was present after the reset. This is acceptable for the current
take-runner contract because controller/program events before the first scorable
note are preserved as pre-roll evidence and ignored by note scoring.

## Live Takes

### Arpeggiator Smoke

```sh
./build/ht_hanon_take \
  --variant hanon-01-c \
  --port alsa:16:0 \
  --duration 8 \
  --step-ms 1000 \
  --start-on-first-note \
  --db build/pc4-headless-smoke.sqlite
```

Result:

```text
session_id: take-1777474161-5260-15690
total_events: 129
note_on_events: 64
controller_events: 1
other_events: 64
analysis_summary: wrong=16 missed=0 extra=48 weak=8
```

This proved live capture, SQLite persistence, timestamp normalization, and
analysis invocation. The musical result was intentionally not accepted because
the PC4 arpeggiator/pattern produced many extra notes.

### Manual One-Hand Attempt

```sh
./build/ht_hanon_take \
  --variant hanon-01-c \
  --port alsa:16:0 \
  --duration 12 \
  --step-ms 1000 \
  --start-on-first-note \
  --db build/pc4-headless-one-hand.sqlite
```

Result:

```text
session_id: take-1777474360-5676-15998
total_events: 45
note_on_events: 22
controller_events: 0
other_events: 23
analysis_summary: wrong=4 missed=11 extra=17 weak=8
```

This showed a cleaner manual passage, but the DB inspection found an early
cluster of note events before the intended phrase. The useful manual material
started later in the take.

### Clean Headless Take

```sh
./build/ht_hanon_take \
  --variant hanon-01-c \
  --port alsa:16:0 \
  --duration 14 \
  --step-ms 1000 \
  --start-on-first-note \
  --db build/pc4-headless-clean.sqlite
```

Result:

```text
session_id: take-1777474683-5978-15905
device_id: alsa:16:0
total_events: 5
note_on_events: 3
controller_events: 0
other_events: 2
weak_steps: 8
analysis_summary: wrong=1 missed=13 extra=0 weak=8
```

DB inspection of the captured events:

```text
0.0 ms     note_on 60 velocity=84
1120.1 ms  note_on 64 velocity=87
1148.0 ms  note_on 62 velocity=77
1239.1 ms  note_off 60 velocity=48
1269.2 ms  note_off 62 velocity=1
```

The final clean take is accepted as today's proof: MIDI ingress, take-runner
normalization, SQLite evidence, and local Hanon analysis all worked against a
real PC4 input.

The analysis result is not a musical pass for the current pilot overlay. That is
expected because the performed phrase did not match the full expected pitch
coverage for the pilot passage.

## Locked Conclusion

For 2026-04-29, the product milestone is:

- live PC4 MIDI input is visible through Hanon
- `ht_hanon_take` can capture the PC4 through `alsa:16:0`
- events are persisted into SQLite
- first-note normalization is active
- local analysis runs and stores a result
- controller/program init bursts are understood as pre-roll evidence, not a
  blocker for note scoring

Next work should not be more hardware probing. The next product decision is
whether to add a deliberate pre-roll/quiet-start affordance or move to the GUI
practice shell over the proven take-runner.
