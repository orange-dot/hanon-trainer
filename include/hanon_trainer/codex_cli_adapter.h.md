# codex_cli_adapter.h

## Purpose
Declares the local Codex CLI adapter handle, lifetime functions, and generation call.

## Theory
The CLI is an external process boundary. A C library should expose a narrow typed handle rather than raw prompt execution throughout the app.

## Architecture Role
This header is a lower-level integration boundary consumed by `advice_orchestrator.h`.

## Implementation Contract
`ht_codex_cli_open` copies borrowed configuration strings into the handle. `ht_codex_cli_generate` derives a prompt from `ht_advice_request_record` and runs the configured CLI boundary. `ht_codex_cli_close` accepts NULL.

## Ownership And Failure Modes
The caller owns the handle returned through `out_cli`. Invalid paths or timeout values are rejected before any external process is run.

## Test Strategy
`tests/test_codex_cli_adapter.c` covers fake success, failure, and timeout execution. `tests/test_advice_orchestrator.c` covers persistence through the orchestrator.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/ARCHITECTURE.md
- docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md
