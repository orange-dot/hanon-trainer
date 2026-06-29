#ifndef HANON_TRAINER_TAKE_RUNNER_H
#define HANON_TRAINER_TAKE_RUNNER_H

#include <stdbool.h>
#include <stddef.h>

#include <hanon_trainer/ht_types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef bool (*ht_take_cancel_callback)(void* user_data);

/**
 * Capture a live MIDI take, persist it, and run post-session analysis.
 *
 * The runner owns session status transitions and stores normalized MIDI event
 * timestamps in SQLite. The first scorable note-on is timestamp zero when
 * start_on_first_note is enabled. Controller evidence before that note is kept
 * with negative timestamps.
 */
ht_status ht_take_run_live(ht_take_options_record const* options,
                           ht_take_cancel_callback cancel_callback,
                           void* cancel_user_data,
                           ht_take_summary_record* out_summary);

/**
 * Persist already captured events through the same normalization and analysis
 * path as live capture. This is intended for hardware-free tests and fixture
 * replay.
 */
ht_status ht_take_run_recorded(ht_take_options_record const* options,
                               ht_midi_event_record const* raw_events,
                               size_t raw_event_count,
                               ht_take_summary_record* out_summary);

#ifdef __cplusplus
}
#endif

#endif
