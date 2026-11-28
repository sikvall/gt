/**
 * @file gpg_runner.h
 * @brief Subprocess runner for executing GPG with pipe multiplexing.
 *
 * Spawns the GPG executable via POSIX pipes, safely streams standard input,
 * and captures standard output, standard error, and status descriptor data
 * without buffer deadlocks.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_GPG_RUNNER_H
#define GT_GPG_RUNNER_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @def GT_GPG_MAX_CMD_LEN
 * @brief Maximum length of formatted shell command string for educational preview.
 */
#define GT_GPG_MAX_CMD_LEN 2048

/**
 * @brief Structure containing the results of a GPG subprocess invocation.
 */
typedef struct {
    int exit_code;                       /**< Process exit status code */
    char *stdout_buf;                    /**< Captured standard output buffer */
    size_t stdout_len;                   /**< Length of stdout buffer */
    char *stderr_buf;                    /**< Captured standard error buffer */
    size_t stderr_len;                   /**< Length of stderr buffer */
    char *status_buf;                    /**< Captured status-fd (FD 3) output */
    size_t status_len;                   /**< Length of status output */
    char command_str[GT_GPG_MAX_CMD_LEN];/**< Executed command line formatted for user review */
} gt_gpg_result_t;

/**
 * @brief Initialize a GPG result structure to empty state.
 *
 * @param[out] result Pointer to result structure to initialize.
 */
void gt_gpg_result_init(gt_gpg_result_t *result);

/**
 * @brief Compiler-barrier secure memory wipe for passphrases and sensitive buffers.
 *
 * Uses a volatile pointer so optimizing compilers (-O2/-O3) cannot eliminate
 * dead stores before stack buffers go out of scope.
 *
 * @param[in,out] ptr Pointer to memory region to wipe (safe if NULL).
 * @param[in]     len Number of bytes to zero.
 */
void gt_secure_zero(void *ptr, size_t len);

/**
 * @brief Free all dynamically allocated buffers inside a GPG result structure.
 *
 * @param[in,out] result Pointer to result structure to free.
 */
void gt_gpg_result_free(gt_gpg_result_t *result);

/**
 * @brief Execute GPG with the given arguments and optional stdin payload.
 *
 * Multiplexes input and output streams using select/poll to ensure that
 * large streams never deadlock.
 *
 * @param[in] argv NULL-terminated array of command-line arguments.
 * @param[in] input_data Optional buffer to pipe into GPG's stdin (may be NULL).
 * @param[in] input_len Byte length of input buffer.
 * @param[out] result Structure receiving execution results and captured output.
 * @return true if the process executed to completion, false on fork/exec failure.
 */
bool gt_gpg_run(const char *const argv[], const void *input_data,
                size_t input_len, gt_gpg_result_t *result);

/**
 * @brief Format an argument vector into a safe, copy-pasteable shell command string.
 *
 * @param[in] argv NULL-terminated argument array.
 * @param[out] out_buf Destination string buffer.
 * @param[in] max_len Maximum capacity of destination buffer.
 */
void gt_gpg_format_command(const char *const argv[], char *out_buf, size_t max_len);

/**
 * @brief Callback invoked whenever a GPG command line is executed.
 *
 * Used by the TUI layer to automatically update the educational command bar
 * above the status line without coupling the GPG engine to ncurses.
 *
 * @param[in] command_str Null-terminated shell command string.
 */
typedef void (*gt_gpg_cmd_hook_t)(const char *command_str);

/**
 * @brief Register an observer callback for executed GPG commands.
 *
 * @param[in] hook Callback function pointer, or NULL to disable.
 */
void gt_gpg_set_cmd_hook(gt_gpg_cmd_hook_t hook);

/**
 * @brief Notify the registered command observer with a formatted CLI string.
 *
 * @param[in] command_str Null-terminated shell command string.
 */
void gt_gpg_notify_cmd(const char *command_str);

#endif /* GT_GPG_RUNNER_H */
