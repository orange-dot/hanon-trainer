#include <hanon_trainer/codex_cli_adapter.h>

#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <fcntl.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

enum {
    HT_CODEX_PROMPT_CAPACITY = 2048,
    HT_CODEX_POLL_MS = 50
};

struct ht_codex_cli {
    char executable_path[HT_PATH_CAPACITY];
    char model_override[HT_ID_CAPACITY];
    unsigned timeout_ms;
};

static ht_status copy_optional(char* destination, size_t capacity, char const* source) {
    size_t length;

    if ((destination == NULL) || (capacity == 0u)) {
        return HT_ERR_INVALID_ARG;
    }
    destination[0] = '\0';
    if (source == NULL) {
        return HT_OK;
    }
    length = strlen(source);
    if (length >= capacity) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(destination, source, length + 1u);
    return HT_OK;
}

static void zero_result(ht_codex_result* result) {
    if (result != NULL) {
        memset(result, 0, sizeof(*result));
    }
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

static char const* configured_executable(ht_codex_cli const* cli) {
    char const* override = getenv("HT_CODEX_PATH");

    if ((override != NULL) && (override[0] != '\0')) {
        return override;
    }
    return cli->executable_path;
}

static ht_status build_prompt(ht_advice_request_record const* request,
                              char* destination,
                              size_t capacity) {
    int written;

    if ((request == NULL) || (destination == NULL) || (capacity == 0u)) {
        return HT_ERR_INVALID_ARG;
    }
    written = snprintf(destination,
                       capacity,
                       "You are a local Hanon practice coach. Use only this typed "
                       "session summary and return concise practice advice.\n\n"
                       "session_id: %s\n"
                       "variant_id: %s\n"
                       "exercise: %u %s\n"
                       "key: %s\n"
                       "target_tempo: %u\n"
                       "pitch: %s\n"
                       "timing: %s\n"
                       "weak_steps: %s\n"
                       "user_note: %s\n",
                       request->session_id,
                       request->variant_id,
                       request->exercise_number,
                       request->exercise_title,
                       request->key_name,
                       request->target_tempo,
                       request->pitch_summary,
                       request->timing_summary,
                       request->weak_step_summary,
                       request->user_note);
    if ((written < 0) || ((size_t)written >= capacity)) {
        return HT_ERR_BUFFER_TOO_SMALL;
    }
    return HT_OK;
}

#ifndef _WIN32
static int64_t monotonic_ms(void) {
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return ((int64_t)now.tv_sec * 1000) + ((int64_t)now.tv_nsec / 1000000);
}

static void close_fd(int* fd) {
    if ((fd != NULL) && (*fd >= 0)) {
        close(*fd);
        *fd = -1;
    }
}

static void close_pipe(int pipe_fd[2]) {
    close_fd(&pipe_fd[0]);
    close_fd(&pipe_fd[1]);
}

static bool set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags < 0) {
        return false;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

static void append_bytes(char* destination,
                         size_t capacity,
                         size_t* length,
                         char const* source,
                         size_t source_length) {
    size_t available;
    size_t copied;

    if ((destination == NULL) || (capacity == 0u) || (length == NULL) || (source == NULL)) {
        return;
    }
    if (*length >= (capacity - 1u)) {
        return;
    }
    available = (capacity - 1u) - *length;
    copied = (source_length < available) ? source_length : available;
    memcpy(destination + *length, source, copied);
    *length += copied;
    destination[*length] = '\0';
}

static bool write_all(int fd, char const* text) {
    size_t length = strlen(text);
    size_t written = 0u;

    while (written < length) {
        ssize_t rc = write(fd, text + written, length - written);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        written += (size_t)rc;
    }
    return true;
}

static void child_exec(ht_codex_cli const* cli,
                       char const* executable,
                       int stdin_pipe[2],
                       int stdout_pipe[2],
                       int stderr_pipe[2]) {
    dup2(stdin_pipe[0], STDIN_FILENO);
    dup2(stdout_pipe[1], STDOUT_FILENO);
    dup2(stderr_pipe[1], STDERR_FILENO);
    close_pipe(stdin_pipe);
    close_pipe(stdout_pipe);
    close_pipe(stderr_pipe);
    if (cli->model_override[0] != '\0') {
        execlp(executable,
               executable,
               "exec",
               "-m",
               cli->model_override,
               "--sandbox",
               "read-only",
               "--ask-for-approval",
               "never",
               "-",
               (char*)NULL);
    } else {
        execlp(executable,
               executable,
               "exec",
               "--sandbox",
               "read-only",
               "--ask-for-approval",
               "never",
               "-",
               (char*)NULL);
    }
    _exit(127);
}
#endif

ht_status ht_codex_cli_open(ht_codex_cli** out_cli,
                            char const* executable_path,
                            char const* model_override,
                            unsigned timeout_ms) {
    ht_codex_cli* cli;
    ht_status status;

    if (out_cli != NULL) {
        *out_cli = NULL;
    }
    if ((out_cli == NULL) || (executable_path == NULL) || (timeout_ms == 0u)) {
        return HT_ERR_INVALID_ARG;
    }

    cli = calloc(1u, sizeof(*cli));
    if (cli == NULL) {
        return HT_ERR_IO;
    }

    status = copy_optional(cli->executable_path, sizeof(cli->executable_path), executable_path);
    if (status == HT_OK) {
        status = copy_optional(cli->model_override, sizeof(cli->model_override), model_override);
    }
    if (status != HT_OK) {
        ht_codex_cli_close(cli);
        return status;
    }

    cli->timeout_ms = timeout_ms;
    *out_cli = cli;
    return HT_OK;
}

ht_status ht_codex_cli_generate(ht_codex_cli* cli,
                                ht_advice_request_record const* request,
                                ht_codex_result* out_result) {
    char prompt[HT_CODEX_PROMPT_CAPACITY];
    ht_status status;

    zero_result(out_result);
    if ((cli == NULL) || (request == NULL) || (out_result == NULL)) {
        return HT_ERR_INVALID_ARG;
    }

    status = build_prompt(request, prompt, sizeof(prompt));
    if (status != HT_OK) {
        return status;
    }

#ifdef _WIN32
    out_result->generation_status = HT_GENERATION_FAILED;
    out_result->exit_code = -1;
    set_text_lossy(out_result->error_text,
                   sizeof(out_result->error_text),
                   "Codex process execution is not implemented on this platform");
    return HT_ERR_UNSUPPORTED;
#else
    {
        char const* executable = configured_executable(cli);
        int stdin_pipe[2] = {-1, -1};
        int stdout_pipe[2] = {-1, -1};
        int stderr_pipe[2] = {-1, -1};
        pid_t child;
        int child_status = 0;
        bool child_done = false;
        bool stdout_open = true;
        bool stderr_open = true;
        size_t stdout_length = 0u;
        size_t stderr_length = 0u;
        int64_t deadline_ms = monotonic_ms() + (int64_t)cli->timeout_ms;

        if ((pipe(stdin_pipe) != 0) || (pipe(stdout_pipe) != 0) || (pipe(stderr_pipe) != 0)) {
            close_pipe(stdin_pipe);
            close_pipe(stdout_pipe);
            close_pipe(stderr_pipe);
            return HT_ERR_IO;
        }

        child = fork();
        if (child < 0) {
            close_pipe(stdin_pipe);
            close_pipe(stdout_pipe);
            close_pipe(stderr_pipe);
            return HT_ERR_IO;
        }
        if (child == 0) {
            child_exec(cli, executable, stdin_pipe, stdout_pipe, stderr_pipe);
        }

        close_fd(&stdin_pipe[0]);
        close_fd(&stdout_pipe[1]);
        close_fd(&stderr_pipe[1]);
        if (!write_all(stdin_pipe[1], prompt)) {
            close_pipe(stdin_pipe);
            close_pipe(stdout_pipe);
            close_pipe(stderr_pipe);
            (void)kill(child, SIGKILL);
            (void)waitpid(child, &child_status, 0);
            return HT_ERR_IO;
        }
        close_fd(&stdin_pipe[1]);
        (void)set_nonblocking(stdout_pipe[0]);
        (void)set_nonblocking(stderr_pipe[0]);

        while (stdout_open || stderr_open || !child_done) {
            fd_set read_fds;
            struct timeval timeout;
            int max_fd = -1;
            int select_rc;
            int64_t now_ms = monotonic_ms();

            if (now_ms >= deadline_ms) {
                (void)kill(child, SIGKILL);
                (void)waitpid(child, &child_status, 0);
                close_pipe(stdout_pipe);
                close_pipe(stderr_pipe);
                out_result->generation_status = HT_GENERATION_TIMEOUT;
                out_result->exit_code = -1;
                set_text_lossy(out_result->error_text,
                               sizeof(out_result->error_text),
                               "Codex process timed out");
                return HT_OK;
            }

            FD_ZERO(&read_fds);
            if (stdout_open) {
                FD_SET(stdout_pipe[0], &read_fds);
                max_fd = stdout_pipe[0] > max_fd ? stdout_pipe[0] : max_fd;
            }
            if (stderr_open) {
                FD_SET(stderr_pipe[0], &read_fds);
                max_fd = stderr_pipe[0] > max_fd ? stderr_pipe[0] : max_fd;
            }
            timeout.tv_sec = 0;
            timeout.tv_usec = HT_CODEX_POLL_MS * 1000;
            select_rc = (max_fd >= 0) ? select(max_fd + 1, &read_fds, NULL, NULL, &timeout) : 0;
            if ((select_rc < 0) && (errno != EINTR)) {
                close_pipe(stdout_pipe);
                close_pipe(stderr_pipe);
                (void)kill(child, SIGKILL);
                (void)waitpid(child, &child_status, 0);
                return HT_ERR_IO;
            }
            if (select_rc > 0) {
                char buffer[256];
                ssize_t count;

                if (stdout_open && FD_ISSET(stdout_pipe[0], &read_fds)) {
                    count = read(stdout_pipe[0], buffer, sizeof(buffer));
                    if (count > 0) {
                        append_bytes(out_result->output_text,
                                     sizeof(out_result->output_text),
                                     &stdout_length,
                                     buffer,
                                     (size_t)count);
                    } else if (count == 0) {
                        stdout_open = false;
                        close_fd(&stdout_pipe[0]);
                    }
                }
                if (stderr_open && FD_ISSET(stderr_pipe[0], &read_fds)) {
                    count = read(stderr_pipe[0], buffer, sizeof(buffer));
                    if (count > 0) {
                        append_bytes(out_result->error_text,
                                     sizeof(out_result->error_text),
                                     &stderr_length,
                                     buffer,
                                     (size_t)count);
                    } else if (count == 0) {
                        stderr_open = false;
                        close_fd(&stderr_pipe[0]);
                    }
                }
            }

            if (!child_done) {
                pid_t wait_rc = waitpid(child, &child_status, WNOHANG);
                if (wait_rc == child) {
                    child_done = true;
                } else if ((wait_rc < 0) && (errno != EINTR)) {
                    close_pipe(stdout_pipe);
                    close_pipe(stderr_pipe);
                    return HT_ERR_IO;
                }
            }
        }

        out_result->exit_code = WIFEXITED(child_status) ? WEXITSTATUS(child_status) : -1;
        if (out_result->exit_code == 0) {
            out_result->generation_status = HT_GENERATION_COMPLETE;
        } else {
            out_result->generation_status = HT_GENERATION_FAILED;
            if (out_result->error_text[0] == '\0') {
                set_text_lossy(out_result->error_text,
                               sizeof(out_result->error_text),
                               "Codex process failed");
            }
        }
        return HT_OK;
    }
#endif
}

void ht_codex_cli_close(ht_codex_cli* cli) {
    free(cli);
}
