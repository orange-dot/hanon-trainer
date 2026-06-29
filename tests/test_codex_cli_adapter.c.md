# test_codex_cli_adapter.c

## Purpose
Tests the local Codex CLI process adapter with fake executables.

## Theory
Codex process behavior should be tested without real credentials, network
dependency, or a live model call.

## Architecture Role
This is the focused unit test for `codex_cli_adapter`.

## Implementation Contract
On POSIX hosts the test creates short shell scripts for success, nonzero exit,
and timeout behavior. Windows verifies that the adapter reports unsupported
execution for this slice.

## Ownership And Failure Modes
Temporary fake executables are created in the test working directory and removed
after each case.

## Test Strategy
Run through CTest as `ht_test_codex_cli_adapter`.

## Spec Links
- docs/LOCAL_SPEC.md
- docs/ADR/ADR-0008-explicit-local-codex-cli-advice.md
