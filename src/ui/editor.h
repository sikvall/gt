/**
 * @file editor.h
 * @brief Rudimentary full-screen UTF-8 Markdown-aware text editor for gt.
 *
 * Provides a full-screen workspace notepad for composing, opening, editing,
 * and saving Markdown and OpenPGP ASCII-armored messages. Features live
 * Markdown syntax highlighting (headings, fenced code blocks, inline code,
 * bold/italic, blockquotes, lists, horizontal rules, links, and PGP armor
 * banners), UTF-8 codepoint-safe cursor navigation, internal clipboard
 * Cut/Copy/Paste, and mouse click positioning.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_EDITOR_H
#define GT_UI_EDITOR_H

#include "ui/layout.h"
#include <stdbool.h>
#include <stddef.h>
#include <curses.h>

/**
 * @brief Line-level Markdown & OpenPGP syntax classification.
 *
 * Exposed publicly so unit tests can verify Markdown awareness deterministically.
 */
typedef enum {
    GT_MD_LINE_NORMAL = 0,     /**< Standard prose paragraph (with inline spans) */
    GT_MD_LINE_HEADING,        /**< ATX heading (# .. ######) */
    GT_MD_LINE_CODE_FENCE,     /**< Opening or closing ``` or ~~~ code fence */
    GT_MD_LINE_CODE_BODY,      /**< Line inside an active fenced code block */
    GT_MD_LINE_BLOCKQUOTE,     /**< Blockquote line starting with '>' */
    GT_MD_LINE_LIST,           /**< Unordered (-, *, +) or ordered (1.) list item */
    GT_MD_LINE_HRULE,          /**< Thematic break (---, ***, ___) */
    GT_MD_LINE_PGP_HEADER      /**< OpenPGP armor header/footer (-----BEGIN/END PGP...) */
} gt_md_line_kind_t;

/**
 * @brief Classify a single UTF-8 line according to Markdown and OpenPGP rules.
 *
 * @param[in] line           Null-terminated UTF-8 line text.
 * @param[in] in_code_fence  True if an unclosed ``` or ~~~ fence precedes this line.
 * @return Classified gt_md_line_kind_t enum value.
 */
gt_md_line_kind_t gt_editor_classify_md_line(const char *line, bool in_code_fence);

/**
 * @brief Initialize the global Markdown editor buffer to an empty untitled document.
 */
void gt_editor_init(void);

/**
 * @brief Release all heap memory owned by the editor buffer and clipboard.
 */
void gt_editor_free(void);

/**
 * @brief Check whether the full-screen editor is currently open in the client workspace.
 *
 * @return true if visible, false if hidden behind Desktop or Key Manager.
 */
bool gt_editor_is_open(void);

/**
 * @brief Open and focus the full-screen Markdown editor (preserving current buffer).
 */
void gt_editor_open(void);

/**
 * @brief Hide the full-screen editor view while keeping its text buffer in memory.
 */
void gt_editor_close(void);

/**
 * @brief Check whether the editor buffer contains zero non-whitespace characters.
 *
 * @return true if buffer is empty, false if it contains text.
 */
bool gt_editor_is_empty(void);

/**
 * @brief Check whether the editor buffer has unsaved edits.
 *
 * @return true if modified since last load/save/clear.
 */
bool gt_editor_is_modified(void);

/**
 * @brief Prompt the user ("Are you sure? [y/n]") if the editor has unsaved changes.
 *
 * Returns true immediately if the buffer is unmodified (or in headless tests
 * without an active ncurses screen). Otherwise displays a centered confirmation
 * modal so accidental data loss is prevented.
 *
 * @param[in] action_desc Short description of the destructive/exit action.
 * @return true if safe to proceed (unmodified or user confirmed 'y'), false to abort.
 */
bool gt_editor_confirm_discard(const char *action_desc);

/**
 * @brief Retrieve the currently associated file path (or "" if untitled).
 *
 * @return Null-terminated file path string.
 */
const char *gt_editor_get_filepath(void);

/**
 * @brief Check whether the edit buffer is currently in Markdown (.md) mode.
 *
 * Defaults to false (plain text .txt mode). Toggle interactively with Ctrl+L.
 *
 * @return true for Markdown (.md) mode, false for plain text (.txt) mode.
 */
bool gt_editor_is_markdown_mode(void);

/**
 * @brief Explicitly set editor format mode (.md vs .txt).
 *
 * @param[in] enabled True for Markdown (.md), false for plain text (.txt).
 */
void gt_editor_set_markdown_mode(bool enabled);

/**
 * @brief Toggle the edit buffer between plain text (.txt) and Markdown (.md) mode.
 */
void gt_editor_toggle_markdown_mode(void);

/**
 * @brief Retrieve the active text-wrapping column (0 = wrapping disabled).
 *
 * Defaults to 78 columns.
 *
 * @return Active wrap column (> 0) or 0 if wrapping is off.
 */
int gt_editor_get_wrap_col(void);

/**
 * @brief Set the text-wrapping column (<= 0 disables wrapping).
 *
 * @param[in] col Desired wrap column (e.g. 78), or 0 to disable wrapping.
 */
void gt_editor_set_wrap_col(int col);

/**
 * @brief Open the interactive Text Wrapping configuration dialog (Ctrl+W).
 */
void gt_editor_action_config_wrap(void);

/**
 * @brief Retrieve a newly allocated copy of the currently marked selection.
 *
 * Returns NULL if no non-empty text selection is active.
 * Caller must free() the returned buffer.
 *
 * @param[out] out_len Optional pointer receiving selection byte length.
 * @return Heap-allocated UTF-8 selection string, or NULL if nothing is selected.
 */
char *gt_editor_get_selected_text(size_t *out_len);

/**
 * @brief Replace the currently marked selection with @p text.
 *
 * Deletes the marked range, inserts @p text at that position, clears the
 * selection mark, and marks the buffer modified.
 *
 * @param[in] text Replacement UTF-8 string.
 * @param[in] len  Byte length of @p text.
 * @return true if a selection was replaced, false if no selection was active.
 */
bool gt_editor_replace_selection(const char *text, size_t len);

/**
 * @brief Replace the entire editor buffer with a UTF-8 string.
 *
 * Splits @p text on '\n' (stripping optional '\r') into editable lines and
 * resets cursor and scroll position to the top of the document.
 *
 * @param[in] text  UTF-8 text buffer (may be NULL or empty).
 * @param[in] len   Byte length of @p text.
 * @return true on success, false on memory allocation failure.
 */
bool gt_editor_set_text(const char *text, size_t len);

/**
 * @brief Export the entire editor buffer as a single '\n'-delimited UTF-8 string.
 *
 * @param[out] out_len Optional pointer receiving byte length of returned string.
 * @return Dynamically allocated null-terminated buffer (caller must free()), or NULL.
 */
char *gt_editor_get_text(size_t *out_len);

/**
 * @brief Load a UTF-8 or armored ASCII file from disk into the editor buffer.
 *
 * @param[in] filepath Path to file to read.
 * @return true on success, false on I/O error.
 */
bool gt_editor_load_file(const char *filepath);

/**
 * @brief Save the current editor buffer to disk.
 *
 * @param[in] filepath Destination file path.
 * @return true on success, false on I/O error.
 */
bool gt_editor_save_file(const char *filepath);

/**
 * @brief Interactive action: start a fresh untitled Markdown document (File -> New).
 */
void gt_editor_action_new(void);

/**
 * @brief Interactive action: prompt File Dialog and load selected file (File -> Open).
 */
void gt_editor_action_open(void);

/**
 * @brief Interactive action: save buffer via File Dialog (File -> Save).
 */
void gt_editor_action_save(void);

/**
 * @brief Interactive action: cut the current line to the editor clipboard (Edit -> Cut).
 */
void gt_editor_action_cut(void);

/**
 * @brief Interactive action: copy the entire editor buffer to clipboard (Edit -> Copy).
 */
void gt_editor_action_copy(void);

/**
 * @brief Interactive action: paste clipboard text at cursor position (Edit -> Paste).
 */
void gt_editor_action_paste(void);

/**
 * @brief Interactive action: kill one line or to end of line as per Unix standard (Ctrl+K).
 */
void gt_editor_action_kill_line(void);

/**
 * @brief Interactive action: yank (paste) most recently killed/copied text as per Unix standard (Ctrl+Y).
 */
void gt_editor_action_yank(void);

/**
 * @brief Undo the most recent buffer edit (Ctrl+Z).
 */
void gt_editor_action_undo(void);

/**
 * @brief Redo the most recently undone edit (Ctrl+^ / Ctrl+\).
 */
void gt_editor_action_redo(void);

/**
 * @brief Set selection mark at current cursor position (Ctrl+Space).
 */
void gt_editor_set_mark(void);

/**
 * @brief Clear active selection mark and range (Esc).
 */
void gt_editor_clear_mark(void);

/**
 * @brief Select all text in the active editor buffer (Ctrl+A).
 */
void gt_editor_select_all(void);

/**
 * @brief Check whether an active text selection range exists in the editor.
 *
 * @return true if text is marked/selected, false otherwise.
 */
bool gt_editor_has_selection(void);

/**
 * @brief Interactive action: clear the entire editor buffer (Edit -> Clear Buffer).
 */
void gt_editor_action_clear(void);

/**
 * @brief Render the full-screen Markdown-aware editor inside the client workspace.
 *
 * @param[in] layout Pointer to active layout dimensions.
 */
void gt_editor_render(const ui_layout_t *layout);

/**
 * @brief Position the terminal hardware cursor at the active editing cell.
 *
 * Call immediately prior to refresh() when the editor is open and no modal or
 * dropdown menu is active.
 *
 * @param[in] layout Pointer to active layout dimensions.
 */
void gt_editor_place_cursor(const ui_layout_t *layout);

/**
 * @brief Process a keystroke inside the full-screen Markdown editor.
 *
 * @param[in] ch Key code from getch().
 * @return true if handled, false otherwise.
 */
bool gt_editor_handle_key(int ch);

/**
 * @brief Process a mouse click inside the editor text viewport or bottom action bar.
 *
 * @param[in] layout  Pointer to active layout dimensions.
 * @param[in] mouse_x 0-based screen column of mouse event.
 * @param[in] mouse_y 0-based screen row of mouse event.
 * @param[in] bstate  ncurses MEVENT button state bitmask.
 * @return true if consumed by the editor, false otherwise.
 */
bool gt_editor_handle_mouse(const ui_layout_t *layout,
                            int mouse_x, int mouse_y, mmask_t bstate);

#endif /* GT_UI_EDITOR_H */
