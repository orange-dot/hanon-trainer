#include <hanon_trainer/midi_capture.h>
#include <hanon_trainer/take_runner.h>

#include <errno.h>
#include <locale.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    HT_TAKE_EX_USAGE = 64,
    HT_TAKE_MAX_DEVICES = 128u,
    HT_TAKE_MAX_DURATION_SECONDS = 3600u
};

typedef struct cli_options {
    bool list_devices;
    ht_take_options_record take;
} cli_options;

static void usage(FILE* stream) {
    fprintf(stream,
            "Usage:\n"
            "  ht_hanon_take --list\n"
            "  ht_hanon_take --variant ID --port DEVICE_ID --duration SECONDS --db PATH "
            "[--corpus PATH] [--step-ms MS] [--start-on-first-note]\n");
}

static int usage_error(char const* message) {
    fprintf(stderr, "usage: %s\n", message);
    usage(stderr);
    return HT_TAKE_EX_USAGE;
}

static bool copy_arg(char* destination, size_t capacity, char const* source) {
    int written;

    if ((destination == NULL) || (capacity == 0u) || (source == NULL) || (source[0] == '\0')) {
        return false;
    }
    written = snprintf(destination, capacity, "%s", source);
    return (written >= 0) && ((size_t)written < capacity);
}

static bool parse_unsigned(char const* text, unsigned* out_value) {
    char* end = NULL;
    unsigned long value;

    if ((text == NULL) || (out_value == NULL) || (text[0] == '\0') || (text[0] == '-')) {
        return false;
    }
    errno = 0;
    value = strtoul(text, &end, 10);
    if ((errno != 0) || (end == text) || (*end != '\0') || (value > 4294967295ul)) {
        return false;
    }
    *out_value = (unsigned)value;
    return true;
}

static int parse_options(int argc, char** argv, cli_options* out_options) {
    int index;

    if (out_options == NULL) {
        return HT_TAKE_EX_USAGE;
    }
    memset(out_options, 0, sizeof(*out_options));
    out_options->take.step_ms = 1000u;
    out_options->take.start_on_first_note = true;
    if (!copy_arg(out_options->take.corpus_path, sizeof(out_options->take.corpus_path), "corpus")) {
        return HT_TAKE_EX_USAGE;
    }

    for (index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--help") == 0) {
            usage(stdout);
            exit(0);
        }
        if (strcmp(argv[index], "--list") == 0) {
            out_options->list_devices = true;
            continue;
        }
        if (strcmp(argv[index], "--variant") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(out_options->take.variant_id,
                             sizeof(out_options->take.variant_id),
                             argv[++index])) {
                return usage_error("--variant requires an id");
            }
            continue;
        }
        if (strcmp(argv[index], "--port") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(out_options->take.midi_device_id,
                             sizeof(out_options->take.midi_device_id),
                             argv[++index])) {
                return usage_error("--port requires a device id");
            }
            continue;
        }
        if (strcmp(argv[index], "--db") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(out_options->take.database_path,
                             sizeof(out_options->take.database_path),
                             argv[++index])) {
                return usage_error("--db requires a path");
            }
            continue;
        }
        if (strcmp(argv[index], "--corpus") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(out_options->take.corpus_path,
                             sizeof(out_options->take.corpus_path),
                             argv[++index])) {
                return usage_error("--corpus requires a path");
            }
            continue;
        }
        if (strcmp(argv[index], "--duration") == 0) {
            unsigned seconds;

            if (((index + 1) >= argc) || !parse_unsigned(argv[++index], &seconds)
                || (seconds == 0u) || (seconds > HT_TAKE_MAX_DURATION_SECONDS)) {
                return usage_error("--duration must be in the range 1..3600");
            }
            out_options->take.duration_ms = seconds * 1000u;
            continue;
        }
        if (strcmp(argv[index], "--step-ms") == 0) {
            if (((index + 1) >= argc) || !parse_unsigned(argv[++index], &out_options->take.step_ms)
                || (out_options->take.step_ms == 0u)) {
                return usage_error("--step-ms must be a positive integer");
            }
            continue;
        }
        if (strcmp(argv[index], "--start-on-first-note") == 0) {
            out_options->take.start_on_first_note = true;
            continue;
        }
        if (strcmp(argv[index], "--no-start-on-first-note") == 0) {
            out_options->take.start_on_first_note = false;
            continue;
        }
        return usage_error("unknown option");
    }

    if (out_options->list_devices) {
        if ((out_options->take.variant_id[0] != '\0') || (out_options->take.midi_device_id[0] != '\0')
            || (out_options->take.database_path[0] != '\0') || (out_options->take.duration_ms != 0u)) {
            return usage_error("--list cannot be combined with take options");
        }
        return 0;
    }

    if (out_options->take.variant_id[0] == '\0') {
        return usage_error("take requires --variant");
    }
    if (out_options->take.midi_device_id[0] == '\0') {
        return usage_error("take requires --port");
    }
    if (out_options->take.database_path[0] == '\0') {
        return usage_error("take requires --db");
    }
    if (out_options->take.duration_ms == 0u) {
        return usage_error("take requires --duration");
    }
    return 0;
}

static int list_devices(void) {
    ht_midi_capture* capture = NULL;
    ht_midi_device_record devices[HT_TAKE_MAX_DEVICES];
    size_t device_count = 0u;
    size_t index;
    ht_status status;

    status = ht_midi_capture_open(&capture);
    if (status != HT_OK) {
        fprintf(stderr, "midi_status: %s\n", ht_status_name(status));
        return 1;
    }
    status = ht_midi_capture_list_devices(capture, devices, HT_TAKE_MAX_DEVICES, &device_count);
    if (status != HT_OK) {
        ht_midi_capture_close(capture);
        fprintf(stderr, "midi_status: %s\n", ht_status_name(status));
        return 1;
    }

    printf("device_id\tname\tdefault\n");
    for (index = 0u; index < device_count; ++index) {
        printf("%s\t%s\t%s\n",
               devices[index].device_id,
               devices[index].display_name,
               devices[index].is_default ? "yes" : "no");
    }
    ht_midi_capture_close(capture);
    return 0;
}

static int run_take(ht_take_options_record const* options) {
    ht_take_summary_record summary;
    ht_status status;

    status = ht_take_run_live(options, NULL, NULL, &summary);
    if (status != HT_OK) {
        fprintf(stderr, "take_status: %s\n", ht_status_name(status));
        return 1;
    }

    printf("session_id: %s\n", summary.session_id);
    printf("device_id: %s\n", options->midi_device_id);
    printf("total_events: %u\n", summary.total_event_count);
    printf("note_on_events: %u\n", summary.note_on_count);
    printf("controller_events: %u\n", summary.controller_count);
    printf("other_events: %u\n", summary.other_count);
    printf("weak_steps: %u\n", summary.weak_step_count);
    printf("analysis_summary: %s\n", summary.analysis_summary);
    return 0;
}

int main(int argc, char** argv) {
    cli_options options;
    int rc;

    setlocale(LC_NUMERIC, "C");
    setvbuf(stdout, NULL, _IOLBF, 0);

    rc = parse_options(argc, argv, &options);
    if (rc != 0) {
        return rc;
    }
    if (options.list_devices) {
        return list_devices();
    }
    return run_take(&options.take);
}
