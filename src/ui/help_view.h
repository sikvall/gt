/**
 * @file help_view.h
 * @brief Built-in interactive Help viewer and About dialog for gt.
 *
 * Provides multi-topic scrollable help documentation covering keyboard
 * shortcuts, screen layout, key management operations, the Markdown-aware
 * editor, message encryption/decryption/signing/verification, and an
 * educational GPG command-line reference. Kept strictly in sync with gt(1).
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_HELP_VIEW_H
#define GT_UI_HELP_VIEW_H

/**
 * @brief Available topic tabs in the built-in help system.
 */
typedef enum {
    GT_HELP_TOPIC_SHORTCUTS     = 0, /**< Global shortcuts, Byobu keys & UI layout */
    GT_HELP_TOPIC_KEY_MGMT      = 1, /**< Key management operations & File Dialog */
    GT_HELP_TOPIC_EDITOR_CRYPTO = 2, /**< Markdown editor & Crypto menu workflows */
    GT_HELP_TOPIC_CLI_GUIDE     = 3, /**< Educational GPG command-line reference */
    GT_HELP_TOPIC_COUNT         = 4  /**< Total number of help topics */
} gt_help_topic_t;

/**
 * @brief Retrieve the display title of a help topic tab.
 *
 * @param[in] topic Topic identifier.
 * @return Null-terminated static title string, or NULL if out of range.
 */
const char *gt_help_get_topic_title(gt_help_topic_t topic);

/**
 * @brief Retrieve the array of text lines for a given help topic.
 *
 * Exposed so both the ncurses help modal and automated unit tests can inspect
 * and verify help documentation completeness.
 *
 * @param[in] topic Topic identifier.
 * @param[out] out_line_count Receives the number of lines in the returned array.
 * @return Pointer to static array of string pointers, or NULL if invalid.
 */
const char *const *gt_help_get_topic_content(gt_help_topic_t topic, int *out_line_count);

/**
 * @brief Display the interactive modal Help viewer starting at the given topic.
 *
 * Supports switching tabs with 1-4, Left/Right, Tab, or mouse clicks, and
 * vertical scrolling with Up/Down, PageUp/PageDown, Home/End.
 *
 * @param[in] initial_topic Initial topic tab to focus.
 */
void gt_help_show(gt_help_topic_t initial_topic);

/**
 * @brief Display the UEI-styled About gt modal dialog.
 */
void gt_help_show_about(void);

#endif /* GT_UI_HELP_VIEW_H */
