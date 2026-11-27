/**
 * @file status.h
 * @brief Bottom status line management and operation result display.
 *
 * Maintains the application status message showing the result of the last
 * executed operation, status alerts, keyboard shortcuts, and resolution warnings.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_STATUS_H
#define GT_UI_STATUS_H

#include "ui/layout.h"
#include <stdbool.h>

/**
 * @def UI_STATUS_MAX_LEN
 * @brief Maximum character capacity for status message buffer.
 */
#define UI_STATUS_MAX_LEN 256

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
 * @brief Initialize the status subsystem with default ready state.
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
 * @brief Render the bottom status line across the terminal width.
 *
 * Displays the operation message on the left, and key hints and resolution
 * state on the right depending on available width.
 *
 * @param[in] layout Pointer to active layout dimensions.
 */
void ui_status_render(const ui_layout_t *layout);

#endif /* GT_UI_STATUS_H */
