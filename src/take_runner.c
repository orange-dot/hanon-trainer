#include <hanon_trainer/take_runner.h>

#include <hanon_trainer/content_catalog.h>
#include <hanon_trainer/midi_capture.h>
#include <hanon_trainer/overlay_store.h>
#include <hanon_trainer/performance_analysis.h>
#include <hanon_trainer/sqlite_store.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

enum {
    HT_TAKE_DEFAULT_STEP_MS = 1000u,
    HT_TAKE_NS_PER_MS = 1000000,
    HT_TAKE_POLL_SLEEP_MS = 2
};

typedef struct ht_event_buffer {
    ht_midi_event_record* items;
    size_t count;
    size_t capacity;
} ht_event_buffer;

static ht_status copy_text(char* destination, size_t capacity, char const* source) {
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

static void set_text_lossy(char* destination, size_t capacity, char const* source) {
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

static void now_text(char* destination, size_t capacity) {
    time_t now;
    struct tm* parts;

    if ((destination == NULL) || (capacity == 0u)) {
        return;
    }
    now = time(NULL);
    parts = gmtime(&now);
    if (parts == NULL) {
        set_text_lossy(destination, capacity, "unknown-time");
        return;
    }
    if (strftime(destination, capacity, "%Y-%m-%dT%H:%M:%SZ", parts) == 0u) {
        set_text_lossy(destination, capacity, "unknown-time");
    }
}

static unsigned current_process_id(void) {
#ifdef _WIN32
    return (unsigned)GetCurrentProcessId();
#else
    return (unsigned)getpid();
#endif
}

static int64_t monotonic_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;

    if (frequency.QuadPart == 0) {
        QueryPerformanceFrequency(&frequency);
    }
    QueryPerformanceCounter(&counter);
    return (int64_t)((counter.QuadPart * 1000LL) / frequency.QuadPart);
#else
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return ((int64_t)now.tv_sec * 1000) + ((int64_t)now.tv_nsec / 1000000);
#endif
}

static void sleep_ms(unsigned milliseconds) {
#ifdef _WIN32
    Sleep(milliseconds);
#else
    struct timespec request;

    request.tv_sec = (time_t)(milliseconds / 1000u);
    request.tv_nsec = (long)(milliseconds % 1000u) * 1000000L;
    (void)nanosleep(&request, NULL);
#endif
}

static ht_status validate_options(ht_take_options_record const* options) {
    if (options == NULL) {
        return HT_ERR_INVALID_ARG;
    }
    if ((options->variant_id[0] == '\0') || (options->midi_device_id[0] == '\0')
        || (options->database_path[0] == '\0') || (options->corpus_path[0] == '\0')
        || (options->duration_ms == 0u) || (options->step_ms == 0u)) {
        return HT_ERR_INVALID_ARG;
    }
    return HT_OK;
}

static ht_status generate_session_id(char* destination, size_t capacity) {
    time_t now = time(NULL);
    int written;

    if ((destination == NULL) || (capacity == 0u)) {
        return HT_ERR_INVALID_ARG;
    }
    written = snprintf(destination,
                       capacity,
                       "take-%lld-%u-%ld",
                       (long long)now,
                       current_process_id(),
                       (long)clock());
    if ((written < 0) || ((size_t)written >= capacity)) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    return HT_OK;
}

static void free_buffer(ht_event_buffer* buffer) {
    if (buffer == NULL) {
        return;
    }
    free(buffer->items);
    memset(buffer, 0, sizeof(*buffer));
}

static ht_status append_event(ht_event_buffer* buffer, ht_midi_event_record const* event) {
    ht_midi_event_record* resized;
    size_t next_capacity;

    if ((buffer == NULL) || (event == NULL)) {
        return HT_ERR_INVALID_ARG;
    }
    if (buffer->count == buffer->capacity) {
        next_capacity = (buffer->capacity == 0u) ? 64u : (buffer->capacity * 2u);
        resized = realloc(buffer->items, next_capacity * sizeof(*resized));
        if (resized == NULL) {
            return HT_ERR_IO;
        }
        buffer->items = resized;
        buffer->capacity = next_capacity;
    }
    buffer->items[buffer->count++] = *event;
    return HT_OK;
}

static unsigned target_tempo_from_step_ms(unsigned step_ms) {
    if (step_ms == 0u) {
        return 0u;
    }
    return 60000u / step_ms;
}

static bool is_scorable_note_on(ht_midi_event_record const* event) {
    return (event != NULL) && (event->event_kind == HT_MIDI_EVENT_NOTE_ON) && (event->data_2 > 0u);
}

static bool find_origin(ht_take_options_record const* options,
                        ht_event_buffer const* buffer,
                        int64_t* out_origin_ns,
                        bool* out_has_scorable_note) {
    size_t index;

    *out_origin_ns = 0;
    *out_has_scorable_note = false;
    if ((buffer == NULL) || (buffer->count == 0u)) {
        return false;
    }
    if (!options->start_on_first_note) {
        *out_origin_ns = buffer->items[0].event_ns;
        return true;
    }
    for (index = 0u; index < buffer->count; ++index) {
        if (is_scorable_note_on(&buffer->items[index])) {
            *out_origin_ns = buffer->items[index].event_ns;
            *out_has_scorable_note = true;
            return true;
        }
    }
    *out_origin_ns = buffer->items[0].event_ns;
    return true;
}

static void count_event(ht_take_summary_record* summary, ht_midi_event_record const* event) {
    if ((summary == NULL) || (event == NULL)) {
        return;
    }
    ++summary->total_event_count;
    if (event->event_kind == HT_MIDI_EVENT_NOTE_ON) {
        ++summary->note_on_count;
    } else if (event->event_kind == HT_MIDI_EVENT_CONTROL_CHANGE) {
        ++summary->controller_count;
    } else {
        ++summary->other_count;
    }
}

static ht_status insert_session(ht_db* db,
                                ht_take_options_record const* options,
                                char const* session_id,
                                ht_capture_status capture_status,
                                ht_analysis_status analysis_status,
                                unsigned duration_ms) {
    ht_session_record session;

    memset(&session, 0, sizeof(session));
    if (copy_text(session.session_id, sizeof(session.session_id), session_id) != HT_OK) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    if (copy_text(session.variant_id, sizeof(session.variant_id), options->variant_id) != HT_OK) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    if (copy_text(session.midi_device_id, sizeof(session.midi_device_id), options->midi_device_id)
        != HT_OK) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    session.target_tempo = target_tempo_from_step_ms(options->step_ms);
    now_text(session.started_at, sizeof(session.started_at));
    now_text(session.ended_at, sizeof(session.ended_at));
    session.duration_ms = duration_ms;
    session.capture_status = capture_status;
    session.analysis_status = analysis_status;
    return ht_db_insert_session(db, &session);
}

static ht_status persist_events(ht_db* db,
                                ht_event_buffer const* buffer,
                                char const* session_id,
                                int64_t origin_ns,
                                ht_take_summary_record* summary) {
    size_t index;

    for (index = 0u; index < buffer->count; ++index) {
        ht_midi_event_record event = buffer->items[index];
        ht_status status;

        set_text_lossy(event.session_id, sizeof(event.session_id), session_id);
        event.sequence_no = (unsigned)(index + 1u);
        event.event_ns -= origin_ns;
        count_event(summary, &event);
        status = ht_db_append_midi_event(db, &event);
        if (status != HT_OK) {
            return status;
        }
    }
    return HT_OK;
}

static ht_status analyze_take(ht_db* db,
                              ht_take_options_record const* options,
                              char const* session_id,
                              ht_take_summary_record* summary) {
    ht_catalog* catalog = NULL;
    ht_overlay_store* overlays = NULL;
    ht_analysis_options_record analysis_options;
    ht_analysis_record analysis;
    ht_status status;

    status = ht_catalog_open(&catalog, options->corpus_path);
    if (status == HT_OK) {
        status = ht_overlay_store_open(&overlays, options->corpus_path);
    }
    if (status == HT_OK) {
        memset(&analysis_options, 0, sizeof(analysis_options));
        analysis_options.step_ms = options->step_ms;
        status = ht_analysis_run_session_with_options(db,
                                                      catalog,
                                                      overlays,
                                                      session_id,
                                                      &analysis_options,
                                                      &analysis);
    }
    if (status == HT_OK) {
        summary->weak_step_count = analysis.weak_step_count;
        set_text_lossy(summary->analysis_summary,
                       sizeof(summary->analysis_summary),
                       analysis.summary_text);
    }

    ht_overlay_store_close(overlays);
    ht_catalog_close(catalog);
    return status;
}

static ht_status persist_and_analyze(ht_take_options_record const* options,
                                     ht_event_buffer const* buffer,
                                     ht_capture_status capture_status,
                                     char const* requested_session_id,
                                     ht_take_summary_record* out_summary) {
    ht_db* db = NULL;
    ht_take_summary_record summary;
    char session_id[HT_ID_CAPACITY];
    int64_t origin_ns = 0;
    bool has_scorable_note = false;
    ht_status status;

    memset(&summary, 0, sizeof(summary));
    if ((requested_session_id != NULL) && (requested_session_id[0] != '\0')) {
        status = copy_text(session_id, sizeof(session_id), requested_session_id);
        if (status != HT_OK) {
            return status;
        }
    } else {
        status = generate_session_id(session_id, sizeof(session_id));
        if (status != HT_OK) {
            return status;
        }
    }
    set_text_lossy(summary.session_id, sizeof(summary.session_id), session_id);

    status = ht_db_open(&db, options->database_path);
    if (status == HT_OK) {
        status = ht_db_migrate(db);
    }
    if (status == HT_OK) {
        status = insert_session(db,
                                options,
                                session_id,
                                HT_CAPTURE_CAPTURING,
                                HT_ANALYSIS_PENDING,
                                options->duration_ms);
    }
    if (status != HT_OK) {
        ht_db_close(db);
        return status;
    }

    (void)find_origin(options, buffer, &origin_ns, &has_scorable_note);
    status = persist_events(db, buffer, session_id, origin_ns, &summary);
    if (status != HT_OK) {
        (void)insert_session(db,
                             options,
                             session_id,
                             HT_CAPTURE_ABORTED,
                             HT_ANALYSIS_FAILED,
                             options->duration_ms);
        ht_db_close(db);
        return status;
    }

    if ((capture_status == HT_CAPTURE_COMPLETED) && has_scorable_note) {
        status = insert_session(db,
                                options,
                                session_id,
                                HT_CAPTURE_COMPLETED,
                                HT_ANALYSIS_PENDING,
                                options->duration_ms);
        if (status == HT_OK) {
            status = analyze_take(db, options, session_id, &summary);
        }
        (void)insert_session(db,
                             options,
                             session_id,
                             HT_CAPTURE_COMPLETED,
                             (status == HT_OK) ? HT_ANALYSIS_COMPLETE : HT_ANALYSIS_FAILED,
                             options->duration_ms);
    } else {
        set_text_lossy(summary.analysis_summary,
                       sizeof(summary.analysis_summary),
                       has_scorable_note ? "capture_aborted" : "no_scorable_notes");
        (void)insert_session(db,
                             options,
                             session_id,
                             capture_status,
                             HT_ANALYSIS_FAILED,
                             options->duration_ms);
        status = HT_OK;
    }

    ht_db_close(db);
    if (out_summary != NULL) {
        *out_summary = summary;
    }
    return status;
}

ht_status ht_take_run_recorded(ht_take_options_record const* options,
                               ht_midi_event_record const* raw_events,
                               size_t raw_event_count,
                               ht_take_summary_record* out_summary) {
    ht_event_buffer buffer;
    size_t index;
    ht_status status;

    if (out_summary != NULL) {
        memset(out_summary, 0, sizeof(*out_summary));
    }
    status = validate_options(options);
    if (status != HT_OK) {
        return status;
    }
    if ((raw_event_count > 0u) && (raw_events == NULL)) {
        return HT_ERR_INVALID_ARG;
    }

    memset(&buffer, 0, sizeof(buffer));
    for (index = 0u; index < raw_event_count; ++index) {
        status = append_event(&buffer, &raw_events[index]);
        if (status != HT_OK) {
            free_buffer(&buffer);
            return status;
        }
    }

    status = persist_and_analyze(options, &buffer, HT_CAPTURE_COMPLETED, NULL, out_summary);
    free_buffer(&buffer);
    return status;
}

ht_status ht_take_run_live(ht_take_options_record const* options,
                           ht_take_cancel_callback cancel_callback,
                           void* cancel_user_data,
                           ht_take_summary_record* out_summary) {
    ht_midi_capture* capture = NULL;
    ht_event_buffer buffer;
    char session_id[HT_ID_CAPACITY];
    int64_t deadline_ms;
    ht_capture_status capture_status = HT_CAPTURE_COMPLETED;
    ht_status status;

    if (out_summary != NULL) {
        memset(out_summary, 0, sizeof(*out_summary));
    }
    status = validate_options(options);
    if (status != HT_OK) {
        return status;
    }
    status = generate_session_id(session_id, sizeof(session_id));
    if (status != HT_OK) {
        return status;
    }

    memset(&buffer, 0, sizeof(buffer));
    status = ht_midi_capture_open(&capture);
    if (status == HT_OK) {
        status = ht_midi_capture_start(capture, options->midi_device_id, session_id);
    }
    if (status != HT_OK) {
        ht_midi_capture_close(capture);
        free_buffer(&buffer);
        return status;
    }

    deadline_ms = monotonic_ms() + (int64_t)options->duration_ms;
    while (monotonic_ms() < deadline_ms) {
        ht_midi_event_record event;
        bool has_event = false;

        if ((cancel_callback != NULL) && cancel_callback(cancel_user_data)) {
            break;
        }
        status = ht_midi_capture_poll_event(capture, &event, &has_event);
        if (status != HT_OK) {
            capture_status = HT_CAPTURE_ABORTED;
            break;
        }
        if (has_event) {
            status = append_event(&buffer, &event);
            if (status != HT_OK) {
                capture_status = HT_CAPTURE_ABORTED;
                break;
            }
            continue;
        }
        sleep_ms(HT_TAKE_POLL_SLEEP_MS);
    }

    (void)ht_midi_capture_stop(capture);
    ht_midi_capture_close(capture);
    status = persist_and_analyze(options, &buffer, capture_status, session_id, out_summary);
    free_buffer(&buffer);
    return status;
}
