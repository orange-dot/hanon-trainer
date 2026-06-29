#include <hanon_trainer/advice_orchestrator.h>
#include <hanon_trainer/midi_capture.h>
#include <hanon_trainer/practice_state.h>
#include <hanon_trainer/score_renderer.h>
#include <hanon_trainer/take_runner.h>

#include <SDL.h>
#include <SDL_ttf.h>

#include <errno.h>
#include <locale.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    GUI_WIDTH = 1180,
    GUI_HEIGHT = 820,
    GUI_BUTTON_HEIGHT = 36,
    GUI_BUTTON_WIDTH = 132
};

typedef struct gui_options {
    ht_take_options_record take;
    char asset_root[HT_PATH_CAPACITY];
    char codex_path[HT_PATH_CAPACITY];
} gui_options;

typedef struct capture_job {
    ht_take_options_record options;
    SDL_atomic_t cancel_requested;
    SDL_atomic_t done;
    ht_status status;
    ht_take_summary_record summary;
} capture_job;

typedef struct gui_button {
    SDL_Rect rect;
    char const* label;
} gui_button;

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

static void usage(FILE* stream) {
    fprintf(stream,
            "Usage: ht_practice_gui --port DEVICE_ID --db PATH [--corpus PATH] "
            "[--asset-root PATH] [--duration SECONDS] [--step-ms MS] "
            "[--codex PATH]\n");
}

static int parse_options(int argc, char** argv, gui_options* options) {
    int index;

    memset(options, 0, sizeof(*options));
    copy_arg(options->take.variant_id, sizeof(options->take.variant_id), "hanon-01-c");
    copy_arg(options->take.corpus_path, sizeof(options->take.corpus_path), "corpus");
    copy_arg(options->asset_root, sizeof(options->asset_root), ".");
    copy_arg(options->codex_path, sizeof(options->codex_path), "codex");
    options->take.duration_ms = 20000u;
    options->take.step_ms = 1000u;
    options->take.start_on_first_note = true;

    for (index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--help") == 0) {
            usage(stdout);
            exit(0);
        }
        if (strcmp(argv[index], "--port") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(options->take.midi_device_id,
                             sizeof(options->take.midi_device_id),
                             argv[++index])) {
                return 2;
            }
            continue;
        }
        if (strcmp(argv[index], "--db") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(options->take.database_path,
                             sizeof(options->take.database_path),
                             argv[++index])) {
                return 2;
            }
            continue;
        }
        if (strcmp(argv[index], "--corpus") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(options->take.corpus_path,
                             sizeof(options->take.corpus_path),
                             argv[++index])) {
                return 2;
            }
            continue;
        }
        if (strcmp(argv[index], "--asset-root") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(options->asset_root, sizeof(options->asset_root), argv[++index])) {
                return 2;
            }
            continue;
        }
        if (strcmp(argv[index], "--duration") == 0) {
            unsigned seconds;

            if (((index + 1) >= argc) || !parse_unsigned(argv[++index], &seconds)
                || (seconds == 0u)) {
                return 2;
            }
            options->take.duration_ms = seconds * 1000u;
            continue;
        }
        if (strcmp(argv[index], "--step-ms") == 0) {
            if (((index + 1) >= argc) || !parse_unsigned(argv[++index], &options->take.step_ms)
                || (options->take.step_ms == 0u)) {
                return 2;
            }
            continue;
        }
        if (strcmp(argv[index], "--codex") == 0) {
            if (((index + 1) >= argc)
                || !copy_arg(options->codex_path, sizeof(options->codex_path), argv[++index])) {
                return 2;
            }
            continue;
        }
        return 2;
    }
    if ((options->take.midi_device_id[0] == '\0') || (options->take.database_path[0] == '\0')) {
        return 2;
    }
    return 0;
}

static bool cancel_callback(void* user_data) {
    capture_job* job = (capture_job*)user_data;

    return SDL_AtomicGet(&job->cancel_requested) != 0;
}

static int capture_thread(void* user_data) {
    capture_job* job = (capture_job*)user_data;

    job->status = ht_take_run_live(&job->options, cancel_callback, job, &job->summary);
    SDL_AtomicSet(&job->done, 1);
    return 0;
}

static char const* font_path(void) {
    char const* env = getenv("HT_FONT_PATH");

    if ((env != NULL) && (env[0] != '\0')) {
        return env;
    }
    return "/usr/share/fonts/adwaita-sans-fonts/AdwaitaSans-Regular.ttf";
}

static void draw_text(SDL_Renderer* renderer,
                      TTF_Font* font,
                      int x,
                      int y,
                      char const* text,
                      SDL_Color color) {
    SDL_Surface* surface;
    SDL_Texture* texture;
    SDL_Rect dst;

    if ((renderer == NULL) || (font == NULL) || (text == NULL) || (text[0] == '\0')) {
        return;
    }
    surface = TTF_RenderUTF8_Blended(font, text, color);
    if (surface == NULL) {
        return;
    }
    texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture != NULL) {
        dst.x = x;
        dst.y = y;
        dst.w = surface->w;
        dst.h = surface->h;
        SDL_RenderCopy(renderer, texture, NULL, &dst);
        SDL_DestroyTexture(texture);
    }
    SDL_FreeSurface(surface);
}

static void draw_button(SDL_Renderer* renderer, TTF_Font* font, gui_button const* button) {
    SDL_Color text = {240u, 244u, 248u, 255u};

    SDL_SetRenderDrawColor(renderer, 46u, 55u, 66u, 255u);
    SDL_RenderFillRect(renderer, &button->rect);
    SDL_SetRenderDrawColor(renderer, 125u, 137u, 151u, 255u);
    SDL_RenderDrawRect(renderer, &button->rect);
    draw_text(renderer, font, button->rect.x + 12, button->rect.y + 8, button->label, text);
}

static bool hit_button(gui_button const* button, int x, int y) {
    return (x >= button->rect.x) && (x < (button->rect.x + button->rect.w))
           && (y >= button->rect.y) && (y < (button->rect.y + button->rect.h));
}

static void load_device_status(char* destination, size_t capacity) {
    ht_midi_capture* capture = NULL;
    ht_midi_device_record devices[4];
    size_t device_count = 0u;
    size_t index;
    size_t used = 0u;
    ht_status status;

    if ((destination == NULL) || (capacity == 0u)) {
        return;
    }
    destination[0] = '\0';
    status = ht_midi_capture_open(&capture);
    if (status == HT_OK) {
        status = ht_midi_capture_list_devices(capture,
                                              devices,
                                              sizeof(devices) / sizeof(devices[0]),
                                              &device_count);
    }
    if (status != HT_OK) {
        snprintf(destination, capacity, "MIDI status: %s", ht_status_name(status));
        ht_midi_capture_close(capture);
        return;
    }
    used = (size_t)snprintf(destination, capacity, "MIDI ports: %u", (unsigned)device_count);
    for (index = 0u; (index < device_count) && (index < 3u) && (used < capacity); ++index) {
        int written = snprintf(destination + used,
                               capacity - used,
                               " | %.32s",
                               devices[index].device_id);
        if (written < 0) {
            break;
        }
        used += (size_t)written;
    }
    ht_midi_capture_close(capture);
}

static void run_advice(gui_options const* options, ht_practice_state_record* state) {
    ht_db* db = NULL;
    ht_catalog* catalog = NULL;
    ht_codex_cli* cli = NULL;
    ht_advice_record advice;
    ht_status status;

    if (ht_practice_state_start_advice(state) != HT_OK) {
        return;
    }
    status = ht_db_open(&db, options->take.database_path);
    if (status == HT_OK) {
        status = ht_catalog_open(&catalog, options->take.corpus_path);
    }
    if (status == HT_OK) {
        status = ht_codex_cli_open(&cli, options->codex_path, NULL, 30000u);
    }
    if (status == HT_OK) {
        status = ht_advice_generate_for_session(db, catalog, cli, state->last_take.session_id, &advice);
    }
    if (status == HT_OK) {
        (void)ht_practice_state_finish_advice(state,
                                              advice.generation_status,
                                              advice.advice_markdown);
    } else {
        (void)ht_practice_state_finish_advice(state,
                                              HT_GENERATION_FAILED,
                                              ht_status_name(status));
    }
    ht_codex_cli_close(cli);
    ht_catalog_close(catalog);
    ht_db_close(db);
}

static void draw_score_panel(SDL_Renderer* renderer,
                             TTF_Font* font,
                             gui_options const* options,
                             ht_score_renderer* score_renderer) {
    ht_score_renderer_view_request request;
    ht_score_renderer_view_result result;
    SDL_Color title = {236u, 240u, 244u, 255u};
    SDL_Rect score = {28, 28, 760, 520};

    SDL_SetRenderDrawColor(renderer, 245u, 247u, 250u, 255u);
    SDL_RenderFillRect(renderer, &score);
    SDL_SetRenderDrawColor(renderer, 43u, 51u, 62u, 255u);
    SDL_RenderDrawRect(renderer, &score);

    memset(&request, 0, sizeof(request));
    copy_arg(request.corpus_root, sizeof(request.corpus_root), options->take.corpus_path);
    copy_arg(request.asset_root, sizeof(request.asset_root), options->asset_root);
    copy_arg(request.variant_id, sizeof(request.variant_id), options->take.variant_id);
    request.viewport_width_px = (unsigned)score.w;
    request.viewport_height_px = (unsigned)score.h;
    if (ht_score_renderer_render_view(score_renderer, &request, &result) == HT_OK) {
        SDL_Rect active;

        active.x = score.x + result.active_overlay_rect.x;
        active.y = score.y + result.active_overlay_rect.y;
        active.w = result.active_overlay_rect.width;
        active.h = result.active_overlay_rect.height;
        SDL_SetRenderDrawColor(renderer, 196u, 44u, 44u, 255u);
        SDL_RenderDrawRect(renderer, &active);
    }
    draw_text(renderer, font, 42, 42, "Hanon 01C practice score", title);
}

static void draw_ui(SDL_Renderer* renderer,
                    TTF_Font* font,
                    gui_options const* options,
                    ht_practice_state_record const* state,
                    ht_score_renderer* score_renderer,
                    char const* device_status,
                    gui_button const* start_button,
                    gui_button const* stop_button,
                    gui_button const* advice_button) {
    SDL_Color text = {230u, 234u, 239u, 255u};
    SDL_Color muted = {169u, 179u, 191u, 255u};
    char line[256];

    SDL_SetRenderDrawColor(renderer, 24u, 29u, 36u, 255u);
    SDL_RenderClear(renderer);
    draw_score_panel(renderer, font, options, score_renderer);

    draw_text(renderer, font, 828, 34, "Practice", text);
    snprintf(line, sizeof(line), "State: %d", (int)state->state);
    draw_text(renderer, font, 828, 72, line, muted);
    snprintf(line, sizeof(line), "Device: %s", options->take.midi_device_id);
    draw_text(renderer, font, 828, 104, line, muted);
    snprintf(line, sizeof(line), "Step: %u ms", options->take.step_ms);
    draw_text(renderer, font, 828, 136, line, muted);
    draw_text(renderer, font, 828, 166, device_status, muted);

    draw_button(renderer, font, start_button);
    draw_button(renderer, font, stop_button);
    draw_button(renderer, font, advice_button);

    draw_text(renderer, font, 828, 288, "Review", text);
    snprintf(line, sizeof(line), "Session: %s", state->last_take.session_id);
    draw_text(renderer, font, 828, 326, line, muted);
    snprintf(line, sizeof(line), "Events: %u notes: %u ctrl: %u other: %u",
             state->last_take.total_event_count,
             state->last_take.note_on_count,
             state->last_take.controller_count,
             state->last_take.other_count);
    draw_text(renderer, font, 828, 358, line, muted);
    snprintf(line, sizeof(line), "Weak steps: %u", state->last_take.weak_step_count);
    draw_text(renderer, font, 828, 390, line, muted);
    snprintf(line,
             sizeof(line),
             "Analysis: %.220s",
             state->last_take.analysis_summary);
    draw_text(renderer, font, 828, 422, line, muted);
    snprintf(line, sizeof(line), "Advice: %s", ht_generation_status_name(state->advice_status));
    draw_text(renderer, font, 828, 486, line, muted);
    draw_text(renderer, font, 828, 518, state->advice_text, muted);

    SDL_RenderPresent(renderer);
}

int main(int argc, char** argv) {
    gui_options options;
    ht_practice_state_record state;
    SDL_Window* window = NULL;
    SDL_Renderer* renderer = NULL;
    SDL_Thread* thread = NULL;
    capture_job job;
    ht_score_renderer* score_renderer = NULL;
    TTF_Font* font = NULL;
    char device_status[HT_SUMMARY_CAPACITY];
    bool running = true;
    gui_button start_button = {{828, 190, GUI_BUTTON_WIDTH, GUI_BUTTON_HEIGHT}, "Start"};
    gui_button stop_button = {{972, 190, GUI_BUTTON_WIDTH, GUI_BUTTON_HEIGHT}, "Stop"};
    gui_button advice_button = {{828, 238, 184, GUI_BUTTON_HEIGHT}, "Generate Advice"};

    setlocale(LC_NUMERIC, "C");
    if (parse_options(argc, argv, &options) != 0) {
        usage(stderr);
        return 2;
    }
    if (ht_practice_state_init(&state, options.take.variant_id) != HT_OK
        || ht_practice_state_arm_device(&state, options.take.midi_device_id) != HT_OK) {
        return 2;
    }
    load_device_status(device_status, sizeof(device_status));
    if ((SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) || (TTF_Init() != 0)) {
        fprintf(stderr, "gui: cannot initialize SDL: %s\n", SDL_GetError());
        return 1;
    }
    font = TTF_OpenFont(font_path(), 16);
    window = SDL_CreateWindow("Hanon Trainer PC4 Practice",
                              SDL_WINDOWPOS_CENTERED,
                              SDL_WINDOWPOS_CENTERED,
                              GUI_WIDTH,
                              GUI_HEIGHT,
                              SDL_WINDOW_SHOWN);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if ((font == NULL) || (window == NULL) || (renderer == NULL)
        || (ht_score_renderer_create(&score_renderer) != HT_OK)) {
        fprintf(stderr, "gui: cannot create window resources\n");
        TTF_CloseFont(font);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    memset(&job, 0, sizeof(job));
    while (running) {
        SDL_Event event;

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_MOUSEBUTTONDOWN) {
                int x = event.button.x;
                int y = event.button.y;

                if (hit_button(&start_button, x, y) && (state.state != HT_PRACTICE_STATE_CAPTURING)) {
                    if (ht_practice_state_start_take(&state) == HT_OK) {
                        memset(&job, 0, sizeof(job));
                        job.options = options.take;
                        SDL_AtomicSet(&job.cancel_requested, 0);
                        SDL_AtomicSet(&job.done, 0);
                        thread = SDL_CreateThread(capture_thread, "hanon-capture", &job);
                    }
                } else if (hit_button(&stop_button, x, y)
                           && (state.state == HT_PRACTICE_STATE_CAPTURING)) {
                    (void)ht_practice_state_stop_take(&state);
                    SDL_AtomicSet(&job.cancel_requested, 1);
                } else if (hit_button(&advice_button, x, y)
                           && (state.state == HT_PRACTICE_STATE_REVIEW)) {
                    run_advice(&options, &state);
                }
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.sym == SDLK_ESCAPE) {
                    running = false;
                }
            }
        }

        if ((thread != NULL) && (SDL_AtomicGet(&job.done) != 0)) {
            int thread_status;

            SDL_WaitThread(thread, &thread_status);
            thread = NULL;
            if (job.status == HT_OK) {
                (void)ht_practice_state_finish_take(&state, &job.summary);
            } else {
                memset(&job.summary, 0, sizeof(job.summary));
                snprintf(job.summary.analysis_summary,
                         sizeof(job.summary.analysis_summary),
                         "%s",
                         ht_status_name(job.status));
                (void)ht_practice_state_finish_take(&state, &job.summary);
            }
        }

        draw_ui(renderer,
                font,
                &options,
                &state,
                score_renderer,
                device_status,
                &start_button,
                &stop_button,
                &advice_button);
        SDL_Delay(16);
    }

    if (thread != NULL) {
        int thread_status;

        SDL_AtomicSet(&job.cancel_requested, 1);
        SDL_WaitThread(thread, &thread_status);
    }
    ht_score_renderer_destroy(score_renderer);
    TTF_CloseFont(font);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
