#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <hanon_trainer/codex_cli_adapter.h>

#ifndef _WIN32
#include <stdlib.h>
#include <sys/stat.h>
#endif

static ht_advice_request_record make_request(void) {
    ht_advice_request_record request = {0};

    snprintf(request.session_id, sizeof(request.session_id), "%s", "codex-session");
    snprintf(request.variant_id, sizeof(request.variant_id), "%s", "fixture-variant-pilot");
    request.exercise_number = 1u;
    snprintf(request.exercise_title, sizeof(request.exercise_title), "%s", "Synthetic");
    snprintf(request.key_name, sizeof(request.key_name), "%s", "C");
    request.target_tempo = 72u;
    snprintf(request.pitch_summary, sizeof(request.pitch_summary), "%s", "wrong=0 missed=0 extra=0");
    snprintf(request.timing_summary, sizeof(request.timing_summary), "%s", "mean_abs_ms=0");
    snprintf(request.weak_step_summary, sizeof(request.weak_step_summary), "%s", "weak_steps=0");
    return request;
}

#ifndef _WIN32
static void write_script(char const* path, char const* body) {
    FILE* output = fopen(path, "w");

    assert(output != NULL);
    fprintf(output, "%s", body);
    fclose(output);
    assert(chmod(path, 0700) == 0);
}

static void assert_success(void) {
    ht_advice_request_record request = make_request();
    ht_codex_result result;
    ht_codex_cli* cli = NULL;

    write_script("fake-codex-success.sh",
                 "#!/bin/sh\ncat >/dev/null\nprintf 'success advice\\n'\n");
    assert(setenv("HT_CODEX_PATH", "./fake-codex-success.sh", 1) == 0);
    assert(ht_codex_cli_open(&cli, "codex", NULL, 1000u) == HT_OK);
    assert(ht_codex_cli_generate(cli, &request, &result) == HT_OK);
    assert(result.generation_status == HT_GENERATION_COMPLETE);
    assert(result.exit_code == 0);
    assert(strstr(result.output_text, "success advice") != NULL);
    ht_codex_cli_close(cli);
    unsetenv("HT_CODEX_PATH");
    remove("fake-codex-success.sh");
}

static void assert_failure(void) {
    ht_advice_request_record request = make_request();
    ht_codex_result result;
    ht_codex_cli* cli = NULL;

    write_script("fake-codex-failure.sh", "#!/bin/sh\necho 'failed hard' >&2\nexit 7\n");
    assert(setenv("HT_CODEX_PATH", "./fake-codex-failure.sh", 1) == 0);
    assert(ht_codex_cli_open(&cli, "codex", NULL, 1000u) == HT_OK);
    assert(ht_codex_cli_generate(cli, &request, &result) == HT_OK);
    assert(result.generation_status == HT_GENERATION_FAILED);
    assert(result.exit_code == 7);
    assert(strstr(result.error_text, "failed hard") != NULL);
    ht_codex_cli_close(cli);
    unsetenv("HT_CODEX_PATH");
    remove("fake-codex-failure.sh");
}

static void assert_timeout(void) {
    ht_advice_request_record request = make_request();
    ht_codex_result result;
    ht_codex_cli* cli = NULL;

    write_script("fake-codex-timeout.sh", "#!/bin/sh\nsleep 2\nprintf 'late\\n'\n");
    assert(setenv("HT_CODEX_PATH", "./fake-codex-timeout.sh", 1) == 0);
    assert(ht_codex_cli_open(&cli, "codex", NULL, 100u) == HT_OK);
    assert(ht_codex_cli_generate(cli, &request, &result) == HT_OK);
    assert(result.generation_status == HT_GENERATION_TIMEOUT);
    assert(strstr(result.error_text, "timed out") != NULL);
    ht_codex_cli_close(cli);
    unsetenv("HT_CODEX_PATH");
    remove("fake-codex-timeout.sh");
}
#endif

int main(void) {
#ifndef _WIN32
    assert_success();
    assert_failure();
    assert_timeout();
#else
    ht_advice_request_record request = make_request();
    ht_codex_result result;
    ht_codex_cli* cli = NULL;

    assert(ht_codex_cli_open(&cli, "codex", NULL, 100u) == HT_OK);
    assert(ht_codex_cli_generate(cli, &request, &result) == HT_ERR_UNSUPPORTED);
    ht_codex_cli_close(cli);
#endif
    return 0;
}
