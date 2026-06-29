#ifndef HANON_TRAINER_PRACTICE_STATE_H
#define HANON_TRAINER_PRACTICE_STATE_H

#include <hanon_trainer/ht_types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ht_practice_state_kind {
    HT_PRACTICE_STATE_BROWSE = 0,
    HT_PRACTICE_STATE_ARMED,
    HT_PRACTICE_STATE_CAPTURING,
    HT_PRACTICE_STATE_REVIEW,
    HT_PRACTICE_STATE_ADVICE_RUNNING
} ht_practice_state_kind;

typedef struct ht_practice_state_record {
    ht_practice_state_kind state;
    char variant_id[HT_ID_CAPACITY];
    char midi_device_id[HT_ID_CAPACITY];
    ht_take_summary_record last_take;
    ht_generation_status advice_status;
    char advice_text[HT_SUMMARY_CAPACITY];
} ht_practice_state_record;

ht_status ht_practice_state_init(ht_practice_state_record* state, char const* variant_id);
ht_status ht_practice_state_arm_device(ht_practice_state_record* state, char const* device_id);
ht_status ht_practice_state_start_take(ht_practice_state_record* state);
ht_status ht_practice_state_stop_take(ht_practice_state_record* state);
ht_status ht_practice_state_finish_take(ht_practice_state_record* state,
                                        ht_take_summary_record const* summary);
ht_status ht_practice_state_start_advice(ht_practice_state_record* state);
ht_status ht_practice_state_finish_advice(ht_practice_state_record* state,
                                          ht_generation_status generation_status,
                                          char const* advice_text);

#ifdef __cplusplus
}
#endif

#endif
