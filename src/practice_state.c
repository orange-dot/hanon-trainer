#include <hanon_trainer/practice_state.h>

#include <string.h>

static ht_status copy_required(char* destination, size_t capacity, char const* source) {
    size_t length;

    if ((destination == NULL) || (capacity == 0u) || (source == NULL) || (source[0] == '\0')) {
        return HT_ERR_INVALID_ARG;
    }
    length = strlen(source);
    if (length >= capacity) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(destination, source, length + 1u);
    return HT_OK;
}

static void set_optional(char* destination, size_t capacity, char const* source) {
    size_t length;

    if ((destination == NULL) || (capacity == 0u)) {
        return;
    }
    destination[0] = '\0';
    if (source == NULL) {
        return;
    }
    length = strlen(source);
    if (length >= capacity) {
        length = capacity - 1u;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
}

ht_status ht_practice_state_init(ht_practice_state_record* state, char const* variant_id) {
    ht_status status;

    if (state == NULL) {
        return HT_ERR_INVALID_ARG;
    }
    memset(state, 0, sizeof(*state));
    status = copy_required(state->variant_id, sizeof(state->variant_id), variant_id);
    if (status != HT_OK) {
        memset(state, 0, sizeof(*state));
        return status;
    }
    state->state = HT_PRACTICE_STATE_BROWSE;
    state->advice_status = HT_GENERATION_FAILED;
    return HT_OK;
}

ht_status ht_practice_state_arm_device(ht_practice_state_record* state, char const* device_id) {
    ht_status status;

    if (state == NULL) {
        return HT_ERR_INVALID_ARG;
    }
    if ((state->state == HT_PRACTICE_STATE_CAPTURING)
        || (state->state == HT_PRACTICE_STATE_ADVICE_RUNNING)) {
        return HT_ERR_INVALID_ARG;
    }
    status = copy_required(state->midi_device_id, sizeof(state->midi_device_id), device_id);
    if (status != HT_OK) {
        return status;
    }
    state->state = HT_PRACTICE_STATE_ARMED;
    return HT_OK;
}

ht_status ht_practice_state_start_take(ht_practice_state_record* state) {
    if ((state == NULL) || (state->midi_device_id[0] == '\0')) {
        return HT_ERR_INVALID_ARG;
    }
    if ((state->state != HT_PRACTICE_STATE_ARMED) && (state->state != HT_PRACTICE_STATE_REVIEW)) {
        return HT_ERR_INVALID_ARG;
    }
    memset(&state->last_take, 0, sizeof(state->last_take));
    state->state = HT_PRACTICE_STATE_CAPTURING;
    return HT_OK;
}

ht_status ht_practice_state_stop_take(ht_practice_state_record* state) {
    if ((state == NULL) || (state->state != HT_PRACTICE_STATE_CAPTURING)) {
        return HT_ERR_INVALID_ARG;
    }
    return HT_OK;
}

ht_status ht_practice_state_finish_take(ht_practice_state_record* state,
                                        ht_take_summary_record const* summary) {
    if ((state == NULL) || (summary == NULL) || (state->state != HT_PRACTICE_STATE_CAPTURING)) {
        return HT_ERR_INVALID_ARG;
    }
    state->last_take = *summary;
    state->state = HT_PRACTICE_STATE_REVIEW;
    state->advice_text[0] = '\0';
    return HT_OK;
}

ht_status ht_practice_state_start_advice(ht_practice_state_record* state) {
    if ((state == NULL) || (state->state != HT_PRACTICE_STATE_REVIEW)
        || (state->last_take.session_id[0] == '\0')) {
        return HT_ERR_INVALID_ARG;
    }
    state->state = HT_PRACTICE_STATE_ADVICE_RUNNING;
    return HT_OK;
}

ht_status ht_practice_state_finish_advice(ht_practice_state_record* state,
                                          ht_generation_status generation_status,
                                          char const* advice_text) {
    if ((state == NULL) || (state->state != HT_PRACTICE_STATE_ADVICE_RUNNING)) {
        return HT_ERR_INVALID_ARG;
    }
    state->advice_status = generation_status;
    set_optional(state->advice_text, sizeof(state->advice_text), advice_text);
    state->state = HT_PRACTICE_STATE_REVIEW;
    return HT_OK;
}
