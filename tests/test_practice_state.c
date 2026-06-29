#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <hanon_trainer/practice_state.h>

int main(void) {
    ht_practice_state_record state;
    ht_take_summary_record summary = {0};

    assert(ht_practice_state_init(&state, "hanon-01-c") == HT_OK);
    assert(state.state == HT_PRACTICE_STATE_BROWSE);
    assert(ht_practice_state_start_take(&state) == HT_ERR_INVALID_ARG);

    assert(ht_practice_state_arm_device(&state, "alsa:16:0") == HT_OK);
    assert(state.state == HT_PRACTICE_STATE_ARMED);
    assert(ht_practice_state_start_take(&state) == HT_OK);
    assert(state.state == HT_PRACTICE_STATE_CAPTURING);
    assert(ht_practice_state_arm_device(&state, "alsa:20:0") == HT_ERR_INVALID_ARG);
    assert(ht_practice_state_stop_take(&state) == HT_OK);

    snprintf(summary.session_id, sizeof(summary.session_id), "%s", "take-1");
    summary.total_event_count = 12u;
    summary.weak_step_count = 1u;
    snprintf(summary.analysis_summary, sizeof(summary.analysis_summary), "%s", "weak=1");
    assert(ht_practice_state_finish_take(&state, &summary) == HT_OK);
    assert(state.state == HT_PRACTICE_STATE_REVIEW);
    assert(strcmp(state.last_take.session_id, "take-1") == 0);

    assert(ht_practice_state_start_advice(&state) == HT_OK);
    assert(state.state == HT_PRACTICE_STATE_ADVICE_RUNNING);
    assert(ht_practice_state_finish_advice(&state, HT_GENERATION_COMPLETE, "slow practice") == HT_OK);
    assert(state.state == HT_PRACTICE_STATE_REVIEW);
    assert(state.advice_status == HT_GENERATION_COMPLETE);
    assert(strstr(state.advice_text, "slow") != NULL);

    return 0;
}
