# advice_orchestrator.c

## Purpose
Implements typed request assembly and advice artifact generation.

## Theory
The implementation keeps generated advice downstream of local metrics and catalog facts.

## Architecture Role
This source coordinates `sqlite_store`, `content_catalog`, and `codex_cli_adapter`. It owns persistence of generated or failed advice artifacts, while the adapter owns process execution.

## Implementation Contract
Request construction loads session, variant, and optional analysis data. Generation calls the local adapter, stores complete, failed, or timeout advice artifacts, and leaves local analysis records untouched.

## Ownership And Failure Modes
All strings are copied into caller-owned transfer records. Missing session or catalog data propagates as status errors.

## Test Strategy
`tests/test_advice_orchestrator.c` checks request summaries and generated advice persistence through a fake Codex executable.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/ARCHITECTURE.md
- docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md
