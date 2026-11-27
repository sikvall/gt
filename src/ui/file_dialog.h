/**
 * @file file_dialog.h
 * @brief Borland-styled modal file dialog with directory navigation and filtering.
 *
 * Provides a reusable, keyboard-driven file selection dialog for opening and
 * saving keys, messages, revocation certificates, and configuration files.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_FILE_DIALOG_H
#define GT_UI_FILE_DIALOG_H

#include <stdbool.h>

/**
 * @brief File dialog operation mode.
 */
typedef enum {
    GT_FILE_DIALOG_OPEN = 0, /**< Choose existing file to open/import */
    GT_FILE_DIALOG_SAVE = 1  /**< Choose destination path to save/export */
} gt_file_dialog_mode_t;

/**
 * @brief Display the modal file dialog and return the selected path.
 *
 * Renders a Borland Turbo Vision centered dialog with directory browser,
 * filename input, pattern filter, and [Open]/[Save] and [Cancel] buttons.
 *
 * @param[in] mode Operation mode (GT_FILE_DIALOG_OPEN or GT_FILE_DIALOG_SAVE).
 * @param[in] title Dialog header title (e.g. "Import Key File").
 * @param[in] filter File glob filter (e.g. "*.asc", "*.gpg", or "*").
 * @param[in] default_name Initial filename pre-populated in input field.
 * @return Dynamically allocated absolute file path (caller must free()), or NULL if cancelled.
 */
char *gt_file_dialog_show(gt_file_dialog_mode_t mode,
                          const char *title,
                          const char *filter,
                          const char *default_name);

#endif /* GT_UI_FILE_DIALOG_H */
