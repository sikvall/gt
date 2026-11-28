/**
 * @file gpg_runner.c
 * @brief Implementation of GPG subprocess execution and stream multiplexing.
 *
 * Uses non-blocking POSIX pipes and poll() to stream stdin and collect
 * stdout, stderr, and status-fd (FD 3) without pipe deadlock risks.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "gpg/gpg_runner.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <poll.h>

/* Optional observer hook notified whenever a GPG command is executed */
static gt_gpg_cmd_hook_t s_cmd_hook = NULL;

void gt_gpg_set_cmd_hook(gt_gpg_cmd_hook_t hook)
{
    s_cmd_hook = hook;
}

void gt_gpg_notify_cmd(const char *command_str)
{
    if (s_cmd_hook && command_str && command_str[0] != '\0') {
        s_cmd_hook(command_str);
    }
}

void gt_gpg_result_init(gt_gpg_result_t *result)
{
    if (!result) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->exit_code = -1;
}

void gt_secure_zero(void *ptr, size_t len)
{
    if (!ptr || len == 0) {
        return;
    }
    volatile unsigned char *p = (volatile unsigned char *)ptr;
    while (len--) {
        *p++ = 0;
    }
}

void gt_gpg_result_free(gt_gpg_result_t *result)
{
    if (!result) {
        return;
    }
    free(result->stdout_buf);
    free(result->stderr_buf);
    free(result->status_buf);
    gt_gpg_result_init(result);
}

void gt_gpg_format_command(const char *const argv[], char *out_buf, size_t max_len)
{
    if (!out_buf || max_len == 0) {
        return;
    }

    out_buf[0] = '\0';
    if (!argv) {
        return;
    }

    size_t cur = 0;
    for (int i = 0; argv[i] != NULL; i++) {
        const char *arg = argv[i];
        /* Redact non-empty passphrases in the displayed educational command string */
        if (i > 0 && strcmp(argv[i - 1], "--passphrase") == 0 && arg[0] != '\0') {
            arg = "***";
        }
        bool needs_quotes = (strchr(arg, ' ') != NULL || strchr(arg, '\t') != NULL || arg[0] == '\0');

        if (i > 0 && cur + 1 < max_len) {
            out_buf[cur++] = ' ';
        }

        if (needs_quotes && cur + 1 < max_len) {
            out_buf[cur++] = '"';
        }

        size_t arg_len = strlen(arg);
        for (size_t c = 0; c < arg_len && cur + 1 < max_len; c++) {
            if (arg[c] == '"' || arg[c] == '\\') {
                if (cur + 1 < max_len) out_buf[cur++] = '\\';
            }
            out_buf[cur++] = arg[c];
        }

        if (needs_quotes && cur + 1 < max_len) {
            out_buf[cur++] = '"';
        }
    }
    out_buf[cur < max_len ? cur : max_len - 1] = '\0';
}

/**
 * @brief Helper to append chunk to a dynamic memory buffer.
 */
static bool append_to_buffer(char **buf, size_t *len, size_t *cap, const char *data, size_t size)
{
    if (size == 0) return true;

    if (*len + size + 1 > *cap) {
        size_t new_cap = (*cap == 0) ? 1024 : *cap * 2;
        while (new_cap < *len + size + 1) {
            new_cap *= 2;
        }
        char *new_buf = (char *)realloc(*buf, new_cap);
        if (!new_buf) {
            return false;
        }
        *buf = new_buf;
        *cap = new_cap;
    }

    memcpy(*buf + *len, data, size);
    *len += size;
    (*buf)[*len] = '\0';
    return true;
}

/**
 * @brief Set non-blocking mode on a file descriptor.
 */
static void set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags != -1) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}

bool gt_gpg_run(const char *const argv[], const void *input_data,
                size_t input_len, gt_gpg_result_t *result)
{
    if (!argv || !argv[0] || !result) {
        return false;
    }

    gt_gpg_result_init(result);
    gt_gpg_format_command(argv, result->command_str, sizeof(result->command_str));
    gt_gpg_notify_cmd(result->command_str);

    int pipe_stdin[2];
    int pipe_stdout[2];
    int pipe_stderr[2];
    int pipe_status[2];

    if (pipe(pipe_stdin) < 0 || pipe(pipe_stdout) < 0 ||
        pipe(pipe_stderr) < 0 || pipe(pipe_status) < 0) {
        return false;
    }

    /*
     * Security hardening: never pass passphrases in child argv (visible via
     * /proc/<pid>/cmdline). Rewrite "--passphrase <val>" to "--passphrase-fd 4"
     * and deliver the passphrase over a dedicated anonymous pipe on FD 4.
     */
    const char *exec_argv[132];
    const char *pass_secret = NULL;
    bool use_pass_fd = false;
    int eargc = 0;
    for (int i = 0; argv[i] != NULL && eargc + 2 < 132; i++) {
        if (strcmp(argv[i], "--passphrase") == 0 && argv[i + 1] != NULL) {
            exec_argv[eargc++] = "--passphrase-fd";
            exec_argv[eargc++] = "4";
            pass_secret = argv[i + 1];
            use_pass_fd = true;
            i++; /* skip secret value */
        } else {
            exec_argv[eargc++] = argv[i];
        }
    }
    exec_argv[eargc] = NULL;

    int pipe_pass[2] = { -1, -1 };
    if (use_pass_fd) {
        if (pipe(pipe_pass) != 0) {
            close(pipe_stdin[0]);  close(pipe_stdin[1]);
            close(pipe_stdout[0]); close(pipe_stdout[1]);
            close(pipe_stderr[0]); close(pipe_stderr[1]);
            close(pipe_status[0]); close(pipe_status[1]);
            return false;
        }
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipe_stdin[0]);  close(pipe_stdin[1]);
        close(pipe_stdout[0]); close(pipe_stdout[1]);
        close(pipe_stderr[0]); close(pipe_stderr[1]);
        close(pipe_status[0]); close(pipe_status[1]);
        if (use_pass_fd) { close(pipe_pass[0]); close(pipe_pass[1]); }
        return false;
    }

    if (pid == 0) {
        /*
         * Relocate source descriptors above 10 before dup2 to prevent
         * pipe_stdin (often allocated at FD 3) from colliding with status-fd 3
         * or passphrase-fd 4.
         */
        int s_in   = fcntl(pipe_stdin[0], F_DUPFD, 10);
        int s_out  = fcntl(pipe_stdout[1], F_DUPFD, 10);
        int s_err  = fcntl(pipe_stderr[1], F_DUPFD, 10);
        int s_stat = fcntl(pipe_status[1], F_DUPFD, 10);
        int s_pass = use_pass_fd ? fcntl(pipe_pass[0], F_DUPFD, 10) : -1;

        /* Close original pipe file descriptors */
        close(pipe_stdin[0]);  close(pipe_stdin[1]);
        close(pipe_stdout[0]); close(pipe_stdout[1]);
        close(pipe_stderr[0]); close(pipe_stderr[1]);
        close(pipe_status[0]); close(pipe_status[1]);
        if (use_pass_fd) { close(pipe_pass[0]); close(pipe_pass[1]); }

        /* Bind to standard target descriptors */
        dup2(s_in, STDIN_FILENO);
        dup2(s_out, STDOUT_FILENO);
        dup2(s_err, STDERR_FILENO);
        dup2(s_stat, 3); /* GPG --status-fd */
        if (s_pass >= 0) {
            dup2(s_pass, 4); /* GPG --passphrase-fd */
        }

        /* Close relocated descriptors */
        close(s_in);
        close(s_out);
        close(s_err);
        close(s_stat);
        if (s_pass >= 0) close(s_pass);

        /* Execute target GPG command */
        execvp(exec_argv[0], (char *const *)exec_argv);
        _exit(127);
    }

    /* Parent process: close child-side pipe ends */
    close(pipe_stdin[0]);
    close(pipe_stdout[1]);
    close(pipe_stderr[1]);
    close(pipe_status[1]);
    if (use_pass_fd) {
        close(pipe_pass[0]);
        /* Feed passphrase + newline over FD 4 and wipe temporary buffer immediately */
        size_t plen = pass_secret ? strlen(pass_secret) : 0;
        char pbuf[512];
        size_t to_write = (plen < sizeof(pbuf) - 1) ? plen : (sizeof(pbuf) - 1);
        if (to_write > 0) {
            memcpy(pbuf, pass_secret, to_write);
        }
        pbuf[to_write++] = '\n';
        ssize_t nw = write(pipe_pass[1], pbuf, to_write);
        (void)nw;
        gt_secure_zero(pbuf, sizeof(pbuf));
        close(pipe_pass[1]);
    }

    int fd_in     = pipe_stdin[1];
    int fd_out    = pipe_stdout[0];
    int fd_err    = pipe_stderr[0];
    int fd_status = pipe_status[0];

    set_nonblocking(fd_in);
    set_nonblocking(fd_out);
    set_nonblocking(fd_err);
    set_nonblocking(fd_status);

    size_t in_offset = 0;
    size_t out_cap = 0, err_cap = 0, status_cap = 0;

    struct pollfd fds[4];
    char read_tmp[4096];

    while (fd_in >= 0 || fd_out >= 0 || fd_err >= 0 || fd_status >= 0) {
        int nfds = 0;

        if (fd_in >= 0) {
            fds[nfds].fd = fd_in;
            fds[nfds].events = (in_offset < input_len) ? POLLOUT : 0;
            fds[nfds].revents = 0;
            nfds++;
        }
        if (fd_out >= 0) {
            fds[nfds].fd = fd_out;
            fds[nfds].events = POLLIN | POLLHUP;
            fds[nfds].revents = 0;
            nfds++;
        }
        if (fd_err >= 0) {
            fds[nfds].fd = fd_err;
            fds[nfds].events = POLLIN | POLLHUP;
            fds[nfds].revents = 0;
            nfds++;
        }
        if (fd_status >= 0) {
            fds[nfds].fd = fd_status;
            fds[nfds].events = POLLIN | POLLHUP;
            fds[nfds].revents = 0;
            nfds++;
        }

        if (nfds == 0) break;

        int ret = poll(fds, nfds, 100);
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }

        /* Check stdin write availability */
        if (fd_in >= 0) {
            if (in_offset < input_len) {
                ssize_t w = write(fd_in, (const char *)input_data + in_offset, input_len - in_offset);
                if (w > 0) {
                    in_offset += (size_t)w;
                } else if (w < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                    close(fd_in);
                    fd_in = -1;
                }
            }
            if (in_offset >= input_len && fd_in >= 0) {
                close(fd_in);
                fd_in = -1;
            }
        }

        /* Read from stdout */
        if (fd_out >= 0) {
            ssize_t r = read(fd_out, read_tmp, sizeof(read_tmp));
            if (r > 0) {
                append_to_buffer(&result->stdout_buf, &result->stdout_len, &out_cap, read_tmp, (size_t)r);
            } else if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(fd_out);
                fd_out = -1;
            }
        }

        /* Read from stderr */
        if (fd_err >= 0) {
            ssize_t r = read(fd_err, read_tmp, sizeof(read_tmp));
            if (r > 0) {
                append_to_buffer(&result->stderr_buf, &result->stderr_len, &err_cap, read_tmp, (size_t)r);
            } else if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(fd_err);
                fd_err = -1;
            }
        }

        /* Read from status-fd (FD 3) */
        if (fd_status >= 0) {
            ssize_t r = read(fd_status, read_tmp, sizeof(read_tmp));
            if (r > 0) {
                append_to_buffer(&result->status_buf, &result->status_len, &status_cap, read_tmp, (size_t)r);
            } else if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(fd_status);
                fd_status = -1;
            }
        }
    }

    if (fd_in >= 0) close(fd_in);
    if (fd_out >= 0) close(fd_out);
    if (fd_err >= 0) close(fd_err);
    if (fd_status >= 0) close(fd_status);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            status = -1;
            break;
        }
    }

    if (WIFEXITED(status)) {
        result->exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result->exit_code = 128 + WTERMSIG(status);
    } else {
        result->exit_code = status;
    }

    return true;
}
