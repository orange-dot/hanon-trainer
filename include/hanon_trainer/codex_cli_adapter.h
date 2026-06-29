#ifndef HANON_TRAINER_CODEX_CLI_ADAPTER_H
#define HANON_TRAINER_CODEX_CLI_ADAPTER_H

#include <hanon_trainer/ht_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Open the local Codex CLI adapter boundary.
 *
 * Strings are borrowed during the call and copied into the handle when needed.
 * On success, out_cli receives ownership of a non-null handle.
 */
ht_status ht_codex_cli_open(ht_codex_cli** out_cli,
                            char const* executable_path,
                            char const* model_override,
                            unsigned timeout_ms);

/**
 * Generate local advice by invoking the configured Codex CLI.
 *
 * The prompt is derived only from the typed request. On process failures,
 * out_result is initialized with a generation status and short diagnostic text.
 */
ht_status ht_codex_cli_generate(ht_codex_cli* cli,
                                ht_advice_request_record const* request,
                                ht_codex_result* out_result);

/**
 * Release a Codex CLI adapter handle.
 *
 * Passing NULL is allowed.
 */
void ht_codex_cli_close(ht_codex_cli* cli);

#ifdef __cplusplus
}
#endif

#endif
