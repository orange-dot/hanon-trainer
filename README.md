# hanon-trainer

Local Hanon practice and teaching app in `C`.

## Status

The repo now contains the first C vertical slice with bounded Hanon 01C pilot
analysis data.

Current implementation status:

- C11 CMake/CTest scaffold
- C ABI-style public headers with opaque handles, `ht_status`, fixed transfer
  records, and independent header compilation checks
- TSV-backed catalog loader with one real `hanon-01-c` `pilot_analysis` row
- TSV-backed overlay loader with the first reviewed production overlay and
  synthetic fixtures
- SQLite migration and local store APIs for state, sessions, MIDI events,
  analysis, step results, and advice artifacts
- post-session pitch/timing analysis over persisted MIDI events, including
  two-hand pitch groups for the first Hanon 01C pilot passage
- headless score snapshot rendering with active overlay projection for the
  Hanon 01C pilot passage
- local Codex advice orchestration stub returning `HT_GENERATION_STUBBED`
- SDL2/SDL_ttf and native MIDI compile/link boundaries without opening a
  window or requiring live MIDI hardware
- standalone MIDI hardware probe for local keyboard smoke testing
- companion source documentation checked by CTest

The first Hanon 01C passage has reviewed score coordinates, expected pitch
groups, and timing windows. Full-exercise coverage and fingering-aware scoring
remain outside this slice.

## Build And Test

```sh
scripts/setup-dev-env.sh --verify-only
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

The default MIDI backend is selected from the host OS: ALSA on Linux, CoreMIDI
on macOS, and WinMM on Windows. A deterministic fake backend is available for
hardware-free HAL tests:

```sh
cmake -S . -B build-fake -G Ninja -DHT_MIDI_BACKEND=FAKE
cmake --build build-fake
ctest --test-dir build-fake --output-on-failure
```

GitHub Actions runs native build/test paths on Linux, macOS, and Windows, plus
a fake-backend test path on Linux.

If `corpus/source-pdfs/hanon-exercise-01-c.pdf` is absent in a fresh checkout,
the asset-generation CTest is skipped. If the PDF is present locally, the test
generates and verifies `corpus/runtime/assets/hanon-exercise-01-c.ppm`.

Create a local score snapshot for the Hanon 01C pilot when the runtime PPM
asset exists:

```sh
./build/ht_viewer_snapshot \
  --corpus corpus \
  --asset-root . \
  --variant hanon-01-c \
  --step 0 \
  --viewport 1280x900 \
  --out build/hanon-01c-step0.ppm
```

This snapshot path is headless and does not open an SDL window.

## Hardware MIDI Probe

`ht_midi_probe` is a local MIDI sanity check for real keyboard input. It uses
the same private HAL as `midi_capture`, does not write SQLite, and does not
read stdin.

List readable MIDI source ports:

```sh
./build/ht_midi_probe --list
```

Capture a short table or TSV stream:

```sh
./build/ht_midi_probe --port <device_id> --duration 10 --format table
./build/ht_midi_probe --port <device_id> --duration 10 --format tsv
```

Use the backend-prefixed `device_id` value from `--list`, for example
`alsa:<client>:<port>`, `coremidi:<id>`, or `winmm:<index>`. Stored identifiers
can become stale after reconnects, reboot, or host changes. On Linux, if no
MIDI ports appear, check the USB connection and local access first:

```sh
aconnect -i
groups | grep audio
```

For a known ALSA port on Linux, `aseqdump -p <client>:<port>` is still useful
as an external cross-check when diagnosing driver or permissions problems.

CTest also generates a synthetic Kurzweil PC4-like capture under
`build/generated-fixtures/synthetic-pc4-capture/`. That CI fixture emits raw
MIDI bytes first, replays them through the compiled probe/decoder, and compares
the resulting TSV. It covers aftertouch, controllers, pitchbend, program
change, SysEx, `NOTEON velocity=0`, and multiple channels. Its timestamps are
synthetic and are suitable for parser coverage, not performance timing
analysis.

CTest and CI also replay real-derived, MIDI-only PC4 take fixtures from
`tests/fixtures/pc4-live-midi/`. These fixtures are exported from local lab
captures without committing WAV, pcap, or full capture-manifest data. The set
includes 12 non-empty takes with 9,945 events total, including the 230 second
`2026-04-26-pc4-tui-002` keeper. They exercise the same compiled
`ht_midi_probe` raw replay path as the generated synthetic fixture.

## Headless Hanon Take Capture

`ht_hanon_take` records a MIDI-only practice take, persists normalized events to
SQLite, and runs post-session Hanon analysis.

```sh
./build/ht_hanon_take --list
./build/ht_hanon_take \
  --variant hanon-01-c \
  --port alsa:<client>:<port> \
  --duration 20 \
  --step-ms 1000 \
  --start-on-first-note \
  --db build/pc4-live.sqlite
```

The first scorable note-on becomes `event_ns = 0`. Controller and other MIDI
events before that note are preserved with negative timestamps and ignored by
note scoring.

## Practice GUI

`ht_practice_gui` is the first SDL practice shell over the same take-runner used
by the headless CLI:

```sh
./build/ht_practice_gui \
  --port alsa:<client>:<port> \
  --db build/pc4-live.sqlite \
  --duration 20 \
  --step-ms 1000
```

The GUI shows the score-first practice surface, armed device, Start/Stop take
controls, local review metrics, and an explicit Generate Advice action. Codex is
invoked only when requested; set `HT_CODEX_PATH` or pass `--codex` to choose a
specific executable.

## Corpus Publication Posture

The source PDFs are mirrored from [Hanon-Online](https://www.hanon-online.com/).
The Hanon-Online exercise pages describe the downloadable sheets as Hanon
educational materials and state that users may promote Hanon exercises by
printing and sharing the PDFs.

The public repository tracks corpus metadata and attribution, not the mirrored
PDF files or generated runtime score assets. Local source PDFs remain under
`corpus/source-pdfs/` and are ignored by default.

See [Corpus](corpus/README.md), [Third-Party Notices](THIRD_PARTY_NOTICES.md),
and [License](LICENSE).

## License

Original hanon-trainer code, documentation, metadata, and tooling are licensed
under the MIT License.

Hanon-Online PDFs, sheet-music layouts, site text, and images remain
third-party source material. They are attributed in this repository but are not
relicensed by the MIT License.

## Product Posture

- local-only desktop app for personal practice
- native C implementation with ALSA, CoreMIDI, WinMM, and fake MIDI backends
- score-first experience with keyboard guidance
- MIDI ingress for captured practice takes
- post-session pitch and timing analysis
- explicit local Codex CLI assistance for review summaries and practice advice
- no hidden cloud dependency
- no audio playback engine in the first build
- no microphone capture in the first build

## First-Build Shape

The current architecture target assumes:

- `SDL2` custom UI and rendering
- normalized image-first score assets with app-owned overlays
- C ABI-style public headers with `ht_` identifiers, opaque handles,
  `ht_status` returns, and caller-owned records or buffers
- one public header per semantically connected C library
- explicit translation-unit boundaries for runtime services
- SQLite as the canonical local store
- browser rail, score canvas, guidance area, practice sidebar, and review panel
- a manual `Generate Advice` action that invokes local Codex only after a
  completed take

## Review And Spec Documents

- [Architecture](docs/ARCHITECTURE.md)
- [Local Spec](docs/LOCAL_SPEC.md)
- [UI Concept](docs/UI_CONCEPT.md)
- [Content Pipeline](docs/CONTENT_PIPELINE.md)
- [Data Model](docs/DATA_MODEL.md)
- [Open Questions](docs/OPEN_QUESTIONS.md)
- [Sprint 001: Pilot Analysis Documentation Plan](docs/SPRINT-001-PILOT-TRAINER.md)
- [Review: Sprint 001](docs/REVIEW-SPRINT-001.md)
- [Backlog Refinement](docs/BACKLOG-REFINEMENT.md)
- [Vertical Slice Pre-Manual-Input Review](docs/REVIEW-VERTICAL-SLICE-PRE-MANUAL-INPUT.md)
- [Hanon 01 C Manual Input Checklist](docs/manual-input/hanon-01-c-checklist.md)
- [ADR-0001: SDL2 Custom UI](docs/ADR/ADR-0001-sdl2-custom-ui.md)
- [ADR-0002: Mirrored Image-First Score Assets](docs/ADR/ADR-0002-mirrored-score-assets.md)
- [ADR-0003: Guide-Only V1](docs/ADR/ADR-0003-guide-only-v1.md)
- [ADR-0004: Local-Only Offline Posture](docs/ADR/ADR-0004-local-only-offline-posture.md)
- [ADR-0005: SQLite Local Store](docs/ADR/ADR-0005-sqlite-local-store.md)
- [ADR-0006: MIDI Ingress For Captured Takes](docs/ADR/ADR-0006-midi-ingress-for-captured-takes.md)
- [ADR-0007: Post-Session Pitch And Timing Analysis](docs/ADR/ADR-0007-post-session-pitch-and-timing-analysis.md)
- [ADR-0008: Explicit Local Codex CLI Advice](docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md)
- [ADR-0009: C Library Boundaries And Interface Discipline](docs/ADR/ADR-0009-c-library-boundaries-and-interface-discipline.md)

## What This Pack Settles

This pack now chooses:

- image-first runtime score assets
- manual-first overlay authoring
- staged corpus coverage with explicit support markers
- SQLite now, not JSON-first persistence
- post-session coaching, not live scoring
- pitch and timing analysis in the first build
- explicit local Codex invocation with a compact session summary and exercise
  metadata

## Non-Goals

These items remain intentionally outside the first build:

- live chat-style coaching during active capture
- microphone or audio waveform analysis
- real-time adaptive scoring while the user is playing
- public content redistribution
- engraving-grade notation rendering
- remote sync or account-backed collaboration
