# Review - Hanon PC4 Live Capture, Then GUI Polish

This review evaluates the proposed two-PR plan for:

- PR1: `feature/hanon-pc4-headless-take`, based on `development`
- PR2: `feature/hanon-pc4-practice-gui`, stacked on PR1 until PR1 merges

Target repository:

- `/home/dev/work-base-20260421/workspace/product/hanon-trainer`

Relevant current project surfaces:

- `include/hanon_trainer/midi_capture.h`
- `include/hanon_trainer/performance_analysis.h`
- `include/hanon_trainer/sqlite_store.h`
- `include/hanon_trainer/codex_cli_adapter.h`
- `include/hanon_trainer/advice_orchestrator.h`
- `src/midi_capture.c`
- `src/performance_analysis.c`
- `src/codex_cli_adapter.c`
- `src/advice_orchestrator.c`
- `tools/ht_midi_probe.c`
- `tools/ht_viewer_snapshot.c`
- `CMakeLists.txt`
- `docs/ADR/ADR-0006-midi-ingress-for-captured-takes.md`
- `docs/ADR/ADR-0007-post-session-pitch-and-timing-analysis.md`
- `docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md`
- `docs/ADR/ADR-0009-c-library-boundaries-and-interface-discipline.md`

Modern C Library lens used:

- Chapter 10: keep interface contracts explicit, separate interface and
  implementation, and group code by strong semantic connection.
- Chapter 15: treat failure paths, degraded state, cleanup, and external-tool
  failures as part of the design rather than afterthoughts.
- Existing project ADR-0009 already matches that C-library discipline: opaque
  handles, plain transfer records, status codes, documented ownership, and
  project-owned `ht_` identifiers.

## Verdict

The plan is directionally sound and should remain split into two stacked PRs.

PR1 is the right foundation because it proves the core product promise without
GUI complexity: real PC4 MIDI capture, persisted session evidence, deterministic
post-session analysis, and a reproducible text summary. PR2 is also correctly
scoped as a practice shell over the same flow, not a separate capture path.

Before implementation, the plan needs tighter contracts in five areas:

- timestamp normalization and pre-roll semantics
- the reusable take-runner API boundary
- persisted evidence and schema expectations
- real Codex process execution failure behavior
- GUI state model and headless evidence expectations

## What The Plan Gets Right

- It keeps MIDI-only scope explicit and avoids dragging AG03/audio capture into
  this slice.
- It requires the CLI and GUI to share one reusable capture/analyze layer.
- It preserves the existing public analysis API by adding an options variant
  instead of changing `ht_analysis_run_session(...)`.
- It keeps note scoring limited to `NOTE_ON` while preserving controller and raw
  MIDI evidence.
- It aligns with ADR-0007 by keeping analysis post-session, not live during
  capture.
- It aligns with ADR-0008 by making Codex advice explicit, typed, local, and
  user-triggered.
- It treats the PC4 proof as manual PR evidence instead of requiring hardware in
  CI.

## Blocking Improvements

### B1. Define the take-runner boundary before adding either executable

The plan says to add a reusable take-runner for PR2, but it does not define the
contract. Without that contract, `ht_hanon_take` and `ht_practice_gui` are likely
to grow duplicate lifecycle code.

Proposed improvement:

- Add a new public or internal boundary such as `hanon_take_runner`.
- Keep it free of SDL and terminal formatting.
- Make it own the capture lifecycle, SQLite session insertion/update, event
  persistence, first-note normalization, analysis invocation, and summary
  construction.
- Let CLI and GUI only provide options, progress polling, cancellation, and
  presentation.

Suggested shape:

```c
typedef struct ht_take_runner ht_take_runner;

typedef struct ht_take_options_record {
    char variant_id[HT_ID_CAPACITY];
    char midi_device_id[HT_ID_CAPACITY];
    char database_path[HT_PATH_CAPACITY];
    char corpus_path[HT_PATH_CAPACITY];
    unsigned duration_ms;
    unsigned step_ms;
    bool start_on_first_note;
} ht_take_options_record;

typedef struct ht_take_summary_record {
    char session_id[HT_ID_CAPACITY];
    unsigned total_event_count;
    unsigned note_on_count;
    unsigned controller_count;
    unsigned other_count;
    unsigned weak_step_count;
    char analysis_summary[HT_SUMMARY_CAPACITY];
} ht_take_summary_record;
```

If this boundary is public, document ownership and buffer contracts in the
header. If it is internal, still keep the names `ht_take_...` and keep backend
details out of GUI code.

### B2. Make timestamp normalization a persisted-evidence policy, not just an analysis trick

The plan says the first `NOTE_ON` becomes origin and that pre-origin events are
either preserved, normalized negative, or marked as pre-roll. Those are different
observable data models.

Proposed improvement:

- Store raw capture-relative `event_ns` exactly as captured in SQLite, or store
  normalized `event_ns`, but choose one model explicitly.
- Recommended: store normalized `event_ns` for analysis-facing MIDI events, and
  preserve enough raw evidence in separate fields or raw fixture artifacts when
  needed.
- Define first-note origin as the first `HT_MIDI_EVENT_NOTE_ON` with nonzero
  velocity. Confirm that MIDI "note on velocity 0" is decoded as note-off before
  origin detection.
- Preserve controller/program/pitchbend/pre-roll evidence with negative
  normalized timestamps if it occurred before the first scoring note.
- Explicitly state that analysis ignores `event_ns < 0` for note scoring.
- Include a test where controller movement happens before the first note and the
  first scored step still starts at zero.

This is a blocking contract because `performance_analysis.c` currently assumes a
fixed one-second step grid and ignores negative note-on events only indirectly
through `note_on_owned_by_any_step(...)`.

### B3. Add `step_ms` to all expected-time calculations, not only to summary output

The proposed `ht_analysis_options_record` is right, but the implementation will
need to remove the hard-coded `HT_STEP_NS = 1000000000` assumption.

Proposed improvement:

- Add `step_ms` validation: reject `0`; consider an upper bound that cannot
  overflow `int64_t` when multiplied by step index.
- Convert `step_ms` to nanoseconds once and pass it through helper functions.
- Keep pitch matching independent from `step_ms`.
- Add tests for at least `500`, `1000`, and `2000` ms.
- Include one regression where a note moves from late to on-time when `step_ms`
  changes, proving timing uses options.

Suggested public API:

```c
typedef struct ht_analysis_options_record {
    unsigned step_ms;
    bool start_on_first_note;
} ht_analysis_options_record;

ht_status ht_analysis_run_session_with_options(
    ht_db* db,
    ht_catalog const* catalog,
    ht_overlay_store const* overlays,
    char const* session_id,
    ht_analysis_options_record const* options,
    ht_analysis_record* out_analysis);
```

The existing `ht_analysis_run_session(...)` should delegate with
`step_ms = 1000` and `start_on_first_note = false` or whatever preserves current
test behavior exactly.

### B4. Clarify where `start_on_first_note` actually runs

If PR1 normalizes timestamps during take capture, then analysis does not need to
know `start_on_first_note`. If analysis normalizes after loading events, then
stored events remain raw. The current plan puts the flag in analysis options but
also describes capture-time behavior.

Proposed improvement:

- Prefer capture/take-runner normalization, because both CLI and GUI then persist
  evidence in the same analysis-ready time base.
- Keep `start_on_first_note` in the take options.
- Only keep it in `ht_analysis_options_record` if replay/import tests need to
  analyze raw imported events without rewriting the DB.
- If both places keep the flag, document precedence: take-runner normalizes for
  live capture; analysis option exists for replay/import compatibility.

### B5. Define session status transitions and interrupted-take behavior

The current `ht_session_record` has capture and analysis status fields. The plan
does not define how they change when capture fails, times out, is manually
stopped, or has no first note.

Proposed improvement:

- On start: insert session with `HT_CAPTURE_CAPTURING` and
  `HT_ANALYSIS_PENDING`.
- On normal duration expiry or user stop: set `HT_CAPTURE_COMPLETED`.
- On device/capture error: set `HT_CAPTURE_ABORTED`; analysis should not run
  unless enough events were persisted and the policy says partial analysis is
  allowed.
- On no first note with `start_on_first_note`: complete capture but return a
  clear no-scorable-notes summary; analysis should either return
  `HT_ERR_NOT_FOUND`/`HT_ERR_UNSUPPORTED` or store a failed analysis status.
- On analysis failure: keep MIDI evidence and set `HT_ANALYSIS_FAILED`.

Add a test around the no-first-note path because controller-heavy PC4 presets
can produce useful evidence but no scorable notes.

### B6. Do not make `ht_hanon_take --duration` the only stop policy

The CLI plan is fine for scripted proof, but live practice often needs early
stop. The GUI requires Start/Stop anyway.

Proposed improvement:

- For PR1, allow `--duration` as the upper bound but keep the take-runner
  cancel/stop hook available.
- For PR2, wire the Stop button to that same cancellation path.
- Make event polling avoid busy-spin. Use a small sleep or a HAL wait function
  if available.

### B7. Real Codex advice needs an adapter execution API, not only `open/close`

`codex_cli_adapter.h` currently exposes only `ht_codex_cli_open(...)` and
`ht_codex_cli_close(...)`; `advice_orchestrator.c` ignores the adapter and stores
stubbed advice. PR2 needs a real function boundary for execution.

Proposed improvement:

- Add `ht_codex_cli_generate(...)` or similar to execute the configured
  executable.
- Keep prompt construction in `advice_orchestrator.c` or a small internal helper
  that consumes only `ht_advice_request_record`.
- Make the adapter responsible for process spawning, stdin/stdout/stderr,
  timeout, and exit status mapping.
- Keep the orchestrator responsible for storing `ht_advice_record`.
- Default executable should be resolved as:
  - `HT_CODEX_PATH` when nonempty
  - otherwise `codex` from `PATH`

Suggested shape:

```c
ht_status ht_codex_cli_generate(ht_codex_cli* cli,
                                ht_advice_request_record const* request,
                                ht_codex_result* out_result);
```

### B8. Store failed/timeout advice artifacts without hiding local metrics

The plan says failed/timeout advice should be persisted. That is correct, but the
current `ht_advice_record` has only `advice_markdown` and status, not much room
for stderr or timeout detail.

Proposed improvement:

- On success: `HT_GENERATION_COMPLETE`, stdout copied to `advice_markdown`.
- On nonzero exit: `HT_GENERATION_FAILED`, store a short failure message in
  `advice_markdown` or add a separate error text field in a schema migration.
- On timeout: `HT_GENERATION_TIMEOUT`, terminate/reap the child process and
  store timeout detail.
- In all cases, keep `request_summary`, local analysis metrics, and weak-step
  summaries visible in the GUI.
- Add a fake executable test for success, nonzero exit, large stdout truncation,
  stderr capture, and timeout.

If the schema cannot change in PR2, explicitly document that
`advice_markdown` carries user-visible failure text for failed artifacts.

### B9. PR2 should add a GUI state model before SDL rendering code

The UI state list is good, but tests will be fragile if state transitions live
inside an SDL event loop.

Proposed improvement:

- Add a small UI state model module with no SDL dependency.
- Model states as `BROWSE`, `ARMED`, `CAPTURING`, `REVIEW`, and
  `ADVICE_RUNNING` or equivalent.
- Test transitions with fake device lists and fake take-runner/advice results.
- Keep SDL code as rendering and input adaptation only.

This keeps PR2 consistent with the current project pattern: domain and state are
testable without opening a window, while SDL code remains a boundary.

## Non-Blocking Improvements

### N1. Add CLI output as stable, parseable text

The PR1 proof needs a human transcript, but tests are easier if the output is
stable.

Proposed improvement:

- Print one field per line, using fixed keys:
  - `session_id: ...`
  - `device_id: ...`
  - `total_events: ...`
  - `note_on_events: ...`
  - `controller_events: ...`
  - `other_events: ...`
  - `weak_steps: ...`
  - `analysis_summary: ...`
- Keep progress output on stderr if needed.
- Add `--no-capture` or fixture/replay mode only if needed for tests; otherwise
  test argument parsing through invalid/usage cases.

### N2. Add `--stop-on-enter` only after the first proof works

It would be useful for live manual takes, but it is not necessary for PR1.
Duration-bound capture is enough for the proof transcript.

### N3. Name the generated session ID policy

The plan says "creates `ht_session_record`" but not how session IDs are made.

Proposed improvement:

- Use a deterministic prefix plus timestamp/random suffix that fits
  `HT_ID_CAPACITY`.
- Avoid wall-clock-only IDs if repeated tests can collide.
- Keep the generated ID visible in CLI output and PR transcript.

### N4. Keep companion docs in scope

The repo has `*.h.md`, `*.c.md`, and `ht_companion_docs` tests. Any new public
header, source, executable, or test likely needs matching companion docs.

Proposed improvement:

- Add companion docs in the same PR as the code.
- Mention new files in the PR description.
- Run `ctest --test-dir build --output-on-failure` before publishing.

### N5. Consider a dedicated import/replay executable later

The fixture replay/import tests are valuable. If they start adding too much
test-only logic to `ht_hanon_take`, split a later `ht_midi_import` or test helper
instead of expanding the live-capture CLI.

## Suggested PR1 Scope

PR1 should include:

- `ht_analysis_options_record`
- `ht_analysis_run_session_with_options(...)`
- timing helpers that consume `step_ms`
- first-note normalization policy, preferably in the take-runner
- reusable take-runner module
- `ht_hanon_take`
- argument parsing and usage tests
- PC4 fixture replay/import tests
- controller-heavy fixture test
- companion docs for all new public/source files
- manual PC4 transcript in the PR description

PR1 should avoid:

- SDL code
- Codex execution
- audio capture
- live scoring
- schema expansion beyond what the take-runner truly needs

## Suggested PR2 Scope

PR2 should include:

- `ht_practice_gui`
- SDL/SDL_ttf practice screen using the existing score renderer
- GUI state model tests independent of SDL
- Start/Stop take wired to the PR1 take-runner
- Review panel with local aggregate metrics and weak-step summary
- explicit Generate Advice action
- real `codex_cli_adapter` process execution
- fake Codex executable tests for success, failure, and timeout
- headless SDL snapshot/smoke evidence where practical

PR2 should avoid:

- audio capture
- live scoring
- broad prompt/context attachment
- a separate GUI-only capture path

## Acceptance Criteria Refinements

Recommended PR1 acceptance text:

- `ht_hanon_take --list` lists backend-qualified MIDI device IDs.
- A real PC4 run with `alsa:<client>:<port>` persists a session and MIDI events
  into SQLite.
- First scorable note-on is aligned to `event_ns = 0` when
  `start_on_first_note` is enabled.
- Controller and other MIDI evidence before origin is preserved but ignored by
  note scoring.
- `step_ms` changes timing results without changing pitch scoring.
- Existing CTest remains green without hardware.
- PR description includes the PC4 command transcript, device ID, event counts,
  analysis summary, and weak-step count.

Recommended PR2 acceptance text:

- GUI opens directly to the practice screen for `hanon-01-c`.
- Device list/status is visible without making the screen a MIDI utility.
- Start/Stop produces a persisted take through the same take-runner as PR1.
- Review panel shows local analysis even before advice generation.
- Generate Advice calls the real Codex adapter only on explicit user action.
- Failed/timeout Codex calls store an advice artifact and leave local metrics
  visible.
- Existing CTest remains green; GUI state tests run without real hardware.

## Implementation Order

1. Add analysis options and tests for `step_ms`.
2. Add take-runner data contract and session status behavior.
3. Implement first-note origin normalization with controller-heavy tests.
4. Add `ht_hanon_take` and stable text output.
5. Add real PC4 transcript to PR1.
6. Add GUI state model and tests.
7. Add SDL practice shell around the model and take-runner.
8. Add real Codex adapter execution and fake executable tests.
9. Add review panel advice persistence and failure display.

## Residual Risks

- ALSA device IDs are not durable hardware identities; the PR text should call
  them current-host selectors.
- `HT_SUMMARY_CAPACITY` may be too small for useful advice output. If PR2 keeps
  that limit, truncation must be explicit and tested.
- A fully correct timeout implementation for external processes is platform
  sensitive. PR2 should either scope the adapter to POSIX first or add a
  platform abstraction deliberately.
- If `start_on_first_note` exists in both take-runner and analysis options, the
  implementation can drift. Prefer one owner and keep the other only for replay
  compatibility.

## Bottom Line

Proceed with the stacked-PR plan, but make PR1 define the reusable take-runner
and timestamp contract before adding GUI work. PR2 should consume that contract
as-is and spend its complexity budget on state modeling, review presentation,
and real but bounded Codex execution.
