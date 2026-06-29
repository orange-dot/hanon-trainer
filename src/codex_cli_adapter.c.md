# codex_cli_adapter.c

## Purpose
Implements the local Codex CLI adapter handle and POSIX process execution path.

## Theory
Configuration is copied into a handle so process execution has explicit lifetime and timeout inputs.

## Architecture Role
This is a low-level integration source used by advice orchestration.

## Implementation Contract
Open validates executable path and timeout, copies optional model override, and returns an opaque handle. Generate builds a bounded prompt from the typed advice request, invokes `codex exec -` or `HT_CODEX_PATH`, captures stdout/stderr, maps exit status to generation status, and reports timeout without hiding local analysis.

## Ownership And Failure Modes
The caller owns the handle. Allocation, capacity, spawn, and unsupported-platform failures are surfaced as `ht_status` values or explicit generation statuses.

## Test Strategy
`tests/test_codex_cli_adapter.c` covers process success, failure, and timeout with fake executables.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md
