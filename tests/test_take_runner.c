#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <hanon_trainer/sqlite_store.h>
#include <hanon_trainer/take_runner.h>

static void fill_options(ht_take_options_record* options, char const* database_path) {
    memset(options, 0, sizeof(*options));
    snprintf(options->variant_id, sizeof(options->variant_id), "%s", "fixture-variant-pilot");
    snprintf(options->midi_device_id, sizeof(options->midi_device_id), "%s", "fixture-midi");
    snprintf(options->database_path, sizeof(options->database_path), "%s", database_path);
    snprintf(options->corpus_path,
             sizeof(options->corpus_path),
             "%s",
             HT_SOURCE_DIR "/tests/fixtures/synthetic-corpus");
    options->duration_ms = 3000u;
    options->step_ms = 1000u;
    options->start_on_first_note = true;
}

static ht_midi_event_record make_event(unsigned sequence_no,
                                       int64_t event_ns,
                                       ht_midi_event_kind kind,
                                       unsigned status,
                                       unsigned data_1,
                                       unsigned data_2) {
    ht_midi_event_record event = {0};

    snprintf(event.session_id, sizeof(event.session_id), "%s", "raw-session");
    event.sequence_no = sequence_no;
    event.event_ns = event_ns;
    event.status_byte = status;
    event.data_1 = data_1;
    event.data_2 = data_2;
    event.channel = 1u;
    event.event_kind = kind;
    return event;
}

static void assert_normalized_take(void) {
    char const* database_path = "hanon-take-runner-normalized.sqlite";
    ht_take_options_record options;
    ht_take_summary_record summary;
    ht_midi_event_record raw_events[4];
    ht_midi_event_record stored_events[4];
    ht_session_record session;
    ht_db* db = NULL;
    size_t event_count = 0u;

    remove(database_path);
    fill_options(&options, database_path);
    raw_events[0] = make_event(1u, 100000000, HT_MIDI_EVENT_CONTROL_CHANGE, 0xB0u, 1u, 64u);
    raw_events[1] = make_event(2u, 150000000, HT_MIDI_EVENT_NOTE_ON, 0x90u, 64u, 0u);
    raw_events[2] = make_event(3u, 1000000000, HT_MIDI_EVENT_NOTE_ON, 0x90u, 60u, 100u);
    raw_events[3] = make_event(4u, 2000000000, HT_MIDI_EVENT_NOTE_ON, 0x90u, 62u, 100u);

    assert(ht_take_run_recorded(&options, raw_events, 4u, &summary) == HT_OK);
    assert(summary.total_event_count == 4u);
    assert(summary.controller_count == 1u);
    assert(summary.note_on_count == 3u);
    assert(summary.weak_step_count == 0u);
    assert(strcmp(summary.analysis_summary, "wrong=0 missed=0 extra=0 weak=0") == 0);

    assert(ht_db_open(&db, database_path) == HT_OK);
    assert(ht_db_load_session(db, summary.session_id, &session) == HT_OK);
    assert(session.capture_status == HT_CAPTURE_COMPLETED);
    assert(session.analysis_status == HT_ANALYSIS_COMPLETE);
    assert(ht_db_load_midi_events(db, summary.session_id, stored_events, 4u, &event_count)
           == HT_OK);
    assert(event_count == 4u);
    assert(stored_events[0].event_ns == -900000000);
    assert(stored_events[1].event_ns == -850000000);
    assert(stored_events[2].event_ns == 0);
    assert(stored_events[3].event_ns == 1000000000);
    ht_db_close(db);
    remove(database_path);
}

static void assert_no_scorable_notes(void) {
    char const* database_path = "hanon-take-runner-no-notes.sqlite";
    ht_take_options_record options;
    ht_take_summary_record summary;
    ht_midi_event_record raw_event;
    ht_midi_event_record stored_event;
    ht_session_record session;
    ht_db* db = NULL;
    size_t event_count = 0u;

    remove(database_path);
    fill_options(&options, database_path);
    raw_event = make_event(1u, 250000000, HT_MIDI_EVENT_CONTROL_CHANGE, 0xB0u, 1u, 127u);

    assert(ht_take_run_recorded(&options, &raw_event, 1u, &summary) == HT_OK);
    assert(summary.total_event_count == 1u);
    assert(summary.controller_count == 1u);
    assert(strcmp(summary.analysis_summary, "no_scorable_notes") == 0);

    assert(ht_db_open(&db, database_path) == HT_OK);
    assert(ht_db_load_session(db, summary.session_id, &session) == HT_OK);
    assert(session.capture_status == HT_CAPTURE_COMPLETED);
    assert(session.analysis_status == HT_ANALYSIS_FAILED);
    assert(ht_db_load_midi_events(db, summary.session_id, &stored_event, 1u, &event_count)
           == HT_OK);
    assert(event_count == 1u);
    assert(stored_event.event_ns == 0);
    ht_db_close(db);
    remove(database_path);
}

int main(void) {
    assert_normalized_take();
    assert_no_scorable_notes();
    return 0;
}
