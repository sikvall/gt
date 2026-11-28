/**
 * @file status.h
 * @brief Bottom status line and educational GPG command bar management.
 *
 * Maintains both:
 * 1. The educational GPG command line bar on the row immediately above the
 *    status line (LINES - 2), showing the latest executed GPG command.
 * 2. The bottom status line (LINES - 1), showing the result of the last
 *    operation, keyboard hints, and resolution warnings.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_STATUS_H
#define GT_UI_STATUS_H

#include "ui/layout.h"
#include <stdbool.h>
#include <stddef.h>

/**
 * @def UI_STATUS_MAX_LEN
 * @brief Maximum character capacity for status message buffer.
 */
#define UI_STATUS_MAX_LEN 256

/**
 * @def UI_CMD_MAX_LEN
 * @brief Maximum character capacity for the latest executed GPG command buffer.
 */
#define UI_CMD_MAX_LEN 2048

/**
 * @brief Severity level of the last operation result.
 */
typedef enum {
    UI_STATUS_INFO = 0,    /**< General informational or idle status */
    UI_STATUS_SUCCESS = 1, /**< Operation finished successfully */
    UI_STATUS_WARN = 2,    /**< Non-fatal warning or partial result */
    UI_STATUS_ERROR = 3    /**< Operation failed with error */
} ui_status_level_t;

/**
 * @brief Initialize the status and command line subsystems with default state.
 */
void ui_status_init(void);

/**
 * @brief Set the status message and result from the last operation.
 *
 * Formats a message string to display on the bottom status line.
 *
 * @param[in] level Severity level (INFO, SUCCESS, WARN, ERROR).
 * @param[in] fmt Printf-style format string.
 * @param[in] ... Variable arguments corresponding to format string.
 */
void ui_status_set(ui_status_level_t level, const char *fmt, ...);

/**
 * @brief Retrieve current status message text.
 *
 * @return Null-terminated string representing last status message.
 */
const char *ui_status_get_message(void);

/**
 * @brief Record the latest executed GPG command line for educational display.
 *
 * Displayed on the dedicated command bar immediately above the status line
 * so the user learns how GPG operates on the command line.
 *
 * @param[in] cmd Null-terminated shell command string.
 */
void ui_status_set_command(const char *cmd);

/**
 * @brief Retrieve the latest executed GPG command line string.
 *
 * @return Null-terminated string containing the latest GPG command.
 */
const char *ui_status_get_command(void);

/**
 * @def UI_CMD_HISTORY_MAX
 * @brief Maximum number of executed GPG commands retained in the history log.
 */
#define UI_CMD_HISTORY_MAX 50

/**
 * @brief Retrieve the number of recorded commands in the GPG command history log.
 *
 * @return Count of stored history entries (0 .. UI_CMD_HISTORY_MAX).
 */
int ui_status_get_cmd_history_count(void);

/**
 * @brief Retrieve a recorded GPG command history entry (0 = most recent).
 *
 * @param[in]  index    0-based recency index (0 = latest executed command).
 * @param[out] time_out Optional buffer receiving "HH:MM:SS" timestamp.
 * @param[in]  time_cap Capacity of time_out.
 * @return Null-terminated command string, or NULL if index is out of range.
 */
const char *ui_status_get_cmd_history_entry(int index, char *time_out, size_t time_cap);

/**
 * @brief Clear the recorded GPG command history log.
 */
void ui_status_clear_cmd_history(void);

/**
 * @brief Render the GPG command line bar (LINES - 2) and bottom status line (LINES - 1).
 *
 * @param[in] layout Pointer to active layout dimensions.
 */
void ui_status_render(const ui_layout_t *layout);

#endif /* GT_UI_STATUS_H */
