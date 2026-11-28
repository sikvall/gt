/**
 * @file editor.c
 * @brief Implementation of the full-screen UTF-8 Markdown-aware text editor.
 *
 * Implements dynamic line management, UTF-8 codepoint-safe editing, live
 * Markdown and OpenPGP armor syntax highlighting, mouse cursor placement,
 * file Open/Save integration, and direct Crypto shortcut bindings.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/editor.h"
#include "ui/colors.h"
#include "ui/status.h"
#include "ui/file_dialog.h"
#include "ui/crypto_view.h"
#include "ui/utf8_util.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>
#include <curses.h>

#ifndef KEY_SUP
#  ifdef KEY_SR
#    define KEY_SUP KEY_SR
#  else
#    define KEY_SUP 0623
#  endif
#endif

#ifndef KEY_SDOWN
#  ifdef KEY_SF
#    define KEY_SDOWN KEY_SF
#  else
#    define KEY_SDOWN 0624
#  endif
#endif

#define GT_EDITOR_MAX_UNDO 64

/**
 * @brief Snapshot of buffer text and cursor position for Undo/Redo.
 */
typedef struct {
    char *text;
    int cur_row;
    size_t cur_col_byte;
} gt_editor_snap_t;

/**
 * @brief Internal state of the full-screen Markdown editor singleton.
 */
typedef struct {
    bool is_initialized;     /**< True once initial line array is allocated */
    bool is_open;            /**< True when editor occupies client workspace */
    bool is_modified;        /**< True when buffer has unsaved changes */
    bool markdown_mode;      /**< False = plain text (.txt, default), True = Markdown (.md) */
    int wrap_col;            /**< Auto-wrap column (default 78; 0 = disabled) */
    char filepath[512];      /**< Associated file path, or "" if untitled */
    char **lines;            /**< Dynamic array of null-terminated UTF-8 lines */
    int line_count;          /**< Active line count (always >= 1 when initialized) */
    int line_cap;            /**< Allocated capacity of lines pointer array */
    int cur_row;             /**< 0-based cursor line index */
    size_t cur_col_byte;     /**< Byte offset of cursor within lines[cur_row] */
    int scroll_row;          /**< Top visible 0-based line index */
    int scroll_col;          /**< Horizontal display-column scroll offset */
    char *clipboard;         /**< Internal UTF-8 clipboard buffer */
    bool has_selection;      /**< True when a selection range is active */
    bool mark_active;        /**< True if mark was explicitly anchored with Ctrl+Space */
    bool mouse_dragging;     /**< True while dragging mouse selection in text viewport */
    int mark_row;            /**< 0-based anchor line index */
    size_t mark_col_byte;    /**< Byte offset of anchor within lines[mark_row] */
    gt_editor_snap_t undo_stack[GT_EDITOR_MAX_UNDO]; /**< Undo history snapshots */
    int undo_count;          /**< Active undo stack depth */
    gt_editor_snap_t redo_stack[GT_EDITOR_MAX_UNDO]; /**< Redo history snapshots */
    int redo_count;          /**< Active redo stack depth */
} gt_editor_state_t;

static gt_editor_state_t s_ed;

/* ==========================================================================
 * UTF-8 Codepoint Boundary & Display-Column Helpers
 * ========================================================================== */

/**
 * @brief Determine byte length (1..4) of the UTF-8 sequence starting at @p s.
 */
static size_t utf8_seq_len(const char *s)
{
    unsigned char b = (unsigned char)s[0];
    if (b == 0) return 0;
    if (b < 0x80) return 1;
    if ((b & 0xE0) == 0xC0) {
        if ((s[1] & 0xC0) == 0x80) return 2;
        return 1;
    }
    if ((b & 0xF0) == 0xE0) {
        if ((s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) return 3;
        return 1;
    }
    if ((b & 0xF8) == 0xF0) {
        if ((s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 &&
            (s[3] & 0xC0) == 0x80) return 4;
        return 1;
    }
    return 1;
}

/**
 * @brief Measure terminal display columns occupied by the codepoint at @p s.
 */
static int utf8_char_cols(const char *s, size_t *out_bytes)
{
    size_t n = utf8_seq_len(s);
    if (out_bytes) *out_bytes = n;
    if (n == 0) return 0;

    char tmp[5];
    memcpy(tmp, s, n);
    tmp[n] = '\0';
    int w = gt_utf8_display_width(tmp);
    return (w > 0) ? w : 1;
}

/**
 * @brief Step backward to the start of the previous UTF-8 codepoint in @p line.
 */
static size_t utf8_prev_offset(const char *line, size_t pos)
{
    if (!line || pos == 0) return 0;
    size_t len = strlen(line);
    if (pos > len) pos = len;
    pos--;
    while (pos > 0 && (((unsigned char)line[pos] & 0xC0) == 0x80)) {
        pos--;
    }
    return pos;
}

/**
 * @brief Step forward past the UTF-8 codepoint at @p pos in @p line.
 */
static size_t utf8_next_offset(const char *line, size_t pos)
{
    if (!line) return 0;
    size_t len = strlen(line);
    if (pos >= len) return len;
    size_t adv = utf8_seq_len(line + pos);
    return (pos + adv <= len) ? (pos + adv) : len;
}

/**
 * @brief Compute display-column X offset corresponding to byte offset @p byte_pos.
 */
static int byte_to_display_col(const char *line, size_t byte_pos)
{
    if (!line || byte_pos == 0) return 0;
    size_t len = strlen(line);
    if (byte_pos > len) byte_pos = len;

    int cols = 0;
    size_t i = 0;
    while (i < byte_pos) {
        size_t adv = 0;
        cols += utf8_char_cols(line + i, &adv);
        if (adv == 0) break;
        i += adv;
    }
    return cols;
}

/**
 * @brief Convert a target display column back to the nearest valid UTF-8 byte offset.
 */
static size_t display_col_to_byte(const char *line, int target_col)
{
    if (!line || target_col <= 0) return 0;
    int cols = 0;
    size_t i = 0;
    while (line[i] != '\0') {
        size_t adv = 0;
        int w = utf8_char_cols(line + i, &adv);
        if (adv == 0) break;
        if (cols + w > target_col) {
            break;
        }
        cols += w;
        i += adv;
    }
    return i;
}

/* ==========================================================================
 * Dynamic Line Array Operations
 * ========================================================================== */

/**
 * @brief Duplicate a byte slice as a null-terminated heap string.
 */
static char *dup_slice(const char *src, size_t len)
{
    char *p = (char *)malloc(len + 1);
    if (!p) return NULL;
    if (len > 0 && src) {
        memcpy(p, src, len);
        /* Sanitize any embedded NUL or CR bytes so C-string invariants hold */
        for (size_t i = 0; i < len; i++) {
            if (p[i] == '\0' || p[i] == '\r') {
                p[i] = ' ';
            }
        }
    }
    p[len] = '\0';
    return p;
}

/**
 * @brief Ensure the line pointer array can hold at least @p needed lines.
 */
static bool ensure_line_cap(int needed)
{
    if (needed <= s_ed.line_cap) {
        return true;
    }
    int new_cap = (s_ed.line_cap > 0) ? (s_ed.line_cap * 2) : 64;
    while (new_cap < needed) {
        new_cap *= 2;
    }
    char **new_lines = (char **)realloc(s_ed.lines, (size_t)new_cap * sizeof(char *));
    if (!new_lines) {
        return false;
    }
    s_ed.lines = new_lines;
    s_ed.line_cap = new_cap;
    return true;
}

/**
 * @brief Free all lines in the buffer without freeing the clipboard.
 */
static void free_all_lines(void)
{
    if (s_ed.lines) {
        for (int i = 0; i < s_ed.line_count; i++) {
            free(s_ed.lines[i]);
        }
        free(s_ed.lines);
        s_ed.lines = NULL;
    }
    s_ed.line_count = 0;
    s_ed.line_cap = 0;
}

/**
 * @brief Insert a newly allocated line at @p idx (0..line_count).
 */
static bool insert_line_at(int idx, const char *src, size_t len)
{
    if (idx < 0 || idx > s_ed.line_count) return false;
    if (!ensure_line_cap(s_ed.line_count + 1)) return false;

    char *copy = dup_slice(src, len);
    if (!copy) return false;

    if (idx < s_ed.line_count) {
        memmove(&s_ed.lines[idx + 1], &s_ed.lines[idx],
                (size_t)(s_ed.line_count - idx) * sizeof(char *));
    }
    s_ed.lines[idx] = copy;
    s_ed.line_count++;
    return true;
}

/**
 * @brief Remove the line at @p idx, preserving at least 1 empty line in buffer.
 */
static void remove_line_at(int idx)
{
    if (idx < 0 || idx >= s_ed.line_count) return;
    if (s_ed.line_count == 1) {
        s_ed.lines[0][0] = '\0';
        s_ed.cur_row = 0;
        s_ed.cur_col_byte = 0;
        return;
    }

    free(s_ed.lines[idx]);
    if (idx + 1 < s_ed.line_count) {
        memmove(&s_ed.lines[idx], &s_ed.lines[idx + 1],
                (size_t)(s_ed.line_count - idx - 1) * sizeof(char *));
    }
    s_ed.line_count--;
    if (s_ed.cur_row >= s_ed.line_count) {
        s_ed.cur_row = s_ed.line_count - 1;
    }
}

/**
 * @brief Insert raw bytes into lines[row] at byte offset @p byte_pos.
 */
static bool insert_bytes_in_line(int row, size_t byte_pos, const char *ins, size_t ins_len)
{
    if (row < 0 || row >= s_ed.line_count || ins_len == 0) return true;
    char *old = s_ed.lines[row];
    size_t old_len = strlen(old);
    if (byte_pos > old_len) byte_pos = old_len;

    char *updated = (char *)malloc(old_len + ins_len + 1);
    if (!updated) return false;

    memcpy(updated, old, byte_pos);
    memcpy(updated + byte_pos, ins, ins_len);
    memcpy(updated + byte_pos + ins_len, old + byte_pos, old_len - byte_pos + 1);

    free(old);
    s_ed.lines[row] = updated;
    return true;
}

/**
 * @brief Delete @p del_len bytes starting at @p byte_pos inside lines[row].
 */
static void erase_bytes_in_line(int row, size_t byte_pos, size_t del_len)
{
    if (row < 0 || row >= s_ed.line_count || del_len == 0) return;
    char *line = s_ed.lines[row];
    size_t len = strlen(line);
    if (byte_pos >= len) return;
    if (byte_pos + del_len > len) {
        del_len = len - byte_pos;
    }
    memmove(line + byte_pos, line + byte_pos + del_len, len - byte_pos - del_len + 1);
}

/**
 * @brief Split lines[cur_row] at cur_col_byte (handling Enter key).
 */
static void split_current_line(void)
{
    char *cur = s_ed.lines[s_ed.cur_row];
    size_t len = strlen(cur);
    if (s_ed.cur_col_byte > len) s_ed.cur_col_byte = len;

    const char *tail = cur + s_ed.cur_col_byte;
    size_t tail_len = len - s_ed.cur_col_byte;

    if (insert_line_at(s_ed.cur_row + 1, tail, tail_len)) {
        /* Re-fetch pointer in case insert_line_at reallocated s_ed.lines */
        s_ed.lines[s_ed.cur_row][s_ed.cur_col_byte] = '\0';
        s_ed.cur_row++;
        s_ed.cur_col_byte = 0;
        s_ed.is_modified = true;
    }
}

/**
 * @brief Join lines[row + 1] onto the end of lines[row].
 */
static void join_with_next_line(int row)
{
    if (row < 0 || row + 1 >= s_ed.line_count) return;
    const char *next = s_ed.lines[row + 1];
    size_t cur_len = strlen(s_ed.lines[row]);
    size_t next_len = strlen(next);

    if (insert_bytes_in_line(row, cur_len, next, next_len)) {
        remove_line_at(row + 1);
        s_ed.is_modified = true;
    }
}

/* ==========================================================================
 * Lifecycle, Buffer & File I/O API
 * ========================================================================== */

static void ensure_init(void);

static void clear_snap_stack(gt_editor_snap_t *stack, int *count)
{
    for (int i = 0; i < *count; i++) {
        free(stack[i].text);
        stack[i].text = NULL;
    }
    *count = 0;
}

static void push_snap(gt_editor_snap_t *stack, int *count)
{
    char *txt = gt_editor_get_text(NULL);
    if (!txt) return;

    if (*count >= GT_EDITOR_MAX_UNDO) {
        free(stack[0].text);
        memmove(&stack[0], &stack[1], (GT_EDITOR_MAX_UNDO - 1) * sizeof(gt_editor_snap_t));
        (*count)--;
    }
    stack[*count].text = txt;
    stack[*count].cur_row = s_ed.cur_row;
    stack[*count].cur_col_byte = s_ed.cur_col_byte;
    (*count)++;
}

static void push_undo_snapshot(void)
{
    ensure_init();
    push_snap(s_ed.undo_stack, &s_ed.undo_count);
    clear_snap_stack(s_ed.redo_stack, &s_ed.redo_count);
}

static void restore_snap(const gt_editor_snap_t *snap)
{
    if (!snap || !snap->text) return;
    gt_editor_set_text(snap->text, strlen(snap->text));
    s_ed.cur_row = snap->cur_row;
    if (s_ed.cur_row >= s_ed.line_count) s_ed.cur_row = s_ed.line_count - 1;
    if (s_ed.cur_row < 0) s_ed.cur_row = 0;
    size_t llen = strlen(s_ed.lines[s_ed.cur_row]);
    s_ed.cur_col_byte = (snap->cur_col_byte <= llen) ? snap->cur_col_byte : llen;
    s_ed.has_selection = false;
    s_ed.mark_active = false;
    s_ed.is_modified = true;
}

void gt_editor_init(void)
{
    free_all_lines();
    clear_snap_stack(s_ed.undo_stack, &s_ed.undo_count);
    clear_snap_stack(s_ed.redo_stack, &s_ed.redo_count);
    s_ed.filepath[0] = '\0';
    s_ed.is_modified = false;
    s_ed.markdown_mode = false; /* Default to plain text (.txt) */
    s_ed.wrap_col = 78;         /* Default text wrapping at 78 columns */
    s_ed.cur_row = 0;
    s_ed.cur_col_byte = 0;
    s_ed.scroll_row = 0;
    s_ed.scroll_col = 0;
    s_ed.has_selection = false;
    s_ed.mark_active = false;
    s_ed.mouse_dragging = false;
    s_ed.mark_row = 0;
    s_ed.mark_col_byte = 0;
    insert_line_at(0, "", 0);
    s_ed.is_initialized = true;
}

void gt_editor_free(void)
{
    free_all_lines();
    clear_snap_stack(s_ed.undo_stack, &s_ed.undo_count);
    clear_snap_stack(s_ed.redo_stack, &s_ed.redo_count);
    free(s_ed.clipboard);
    s_ed.clipboard = NULL;
    s_ed.is_open = false;
    s_ed.is_initialized = false;
}

static void ensure_init(void)
{
    if (!s_ed.is_initialized || s_ed.line_count <= 0) {
        gt_editor_init();
    }
}

bool gt_editor_is_open(void)
{
    return s_ed.is_open;
}

void gt_editor_open(void)
{
    ensure_init();
    s_ed.is_open = true;
}

void gt_editor_close(void)
{
    s_ed.is_open = false;
}

bool gt_editor_is_empty(void)
{
    ensure_init();
    for (int i = 0; i < s_ed.line_count; i++) {
        for (const char *p = s_ed.lines[i]; *p != '\0'; p++) {
            if (!isspace((unsigned char)*p)) {
                return false;
            }
        }
    }
    return true;
}

bool gt_editor_is_modified(void)
{
    return s_ed.is_modified;
}

bool gt_editor_confirm_discard(const char *action_desc)
{
    if (!s_ed.is_modified) {
        return true;
    }
    /* Headless unit tests (no ncurses screen) proceed without blocking on getch() */
    if (!stdscr) {
        return true;
    }

    int win_w = (COLS > 60) ? 58 : (COLS - 2);
    int win_h = 9;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    if (win_x < 0) win_x = 0;
    if (win_y < 0) win_y = 0;

    int active_btn = 1; /* Default to [ No (n) ] to prevent accidental data loss */
    bool confirmed = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Unsaved Changes ", true);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        char line1[128];
        gt_utf8_format_col(action_desc && action_desc[0]
                           ? action_desc
                           : "You have unsaved changes in the editor.",
                           win_w - 6, false, line1, sizeof(line1));
        mvaddstr(win_y + 2, win_x + 3, line1);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
        const char *prompt = "Unsaved edits will be lost. Are you sure? [y/n]";
        int pcols = gt_utf8_display_width(prompt);
        int px = win_x + ((pcols < win_w - 4) ? ((win_w - pcols) / 2) : 2);
        mvaddstr(win_y + 4, px, prompt);

        int btn_y = win_y + win_h - 2;
        int yes_x = 0, no_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w,
                                  "[  Yes (y)  ]", "[  No  (n)  ]",
                                  active_btn, &yes_x, &no_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 'y' || ch == 'Y') {
            confirmed = true;
            break;
        }
        if (ch == 'n' || ch == 'N' || ch == 27) {
            confirmed = false;
            break;
        }
        if (ch == KEY_LEFT || ch == KEY_RIGHT || ch == '\t' || ch == KEY_BTAB) {
            active_btn = (active_btn == 0) ? 1 : 0;
            continue;
        }
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
            confirmed = (active_btn == 0);
            break;
        }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED)) &&
                mev.y == btn_y) {
                if (mev.x >= yes_x && mev.x < yes_x + 13) {
                    confirmed = true;
                    break;
                }
                if (mev.x >= no_x && mev.x < no_x + 13) {
                    confirmed = false;
                    break;
                }
            }
        }
    }

    return confirmed;
}

const char *gt_editor_get_filepath(void)
{
    return s_ed.filepath;
}

bool gt_editor_is_markdown_mode(void)
{
    return s_ed.markdown_mode;
}

void gt_editor_set_markdown_mode(bool enabled)
{
    s_ed.markdown_mode = enabled;
}

void gt_editor_toggle_markdown_mode(void)
{
    s_ed.markdown_mode = !s_ed.markdown_mode;
    if (s_ed.markdown_mode) {
        ui_status_set(UI_STATUS_INFO,
                      "Editor format: Markdown (.md) - syntax highlighting on (Ctrl+L for .txt).");
    } else {
        ui_status_set(UI_STATUS_INFO,
                      "Editor format: Plain Text (.txt) (Ctrl+L to switch to .md).");
    }
}

int gt_editor_get_wrap_col(void)
{
    ensure_init();
    return s_ed.wrap_col;
}

void gt_editor_set_wrap_col(int col)
{
    ensure_init();
    if (col <= 0) {
        s_ed.wrap_col = 0;
    } else {
        if (col < 20) col = 20;
        if (col > 500) col = 500;
        s_ed.wrap_col = col;
    }
}

void gt_editor_action_config_wrap(void)
{
    ensure_init();
    if (!stdscr) {
        return;
    }

    bool wrap_enabled = (s_ed.wrap_col > 0);
    char col_buf[16];
    snprintf(col_buf, sizeof(col_buf), "%d", (s_ed.wrap_col > 0) ? s_ed.wrap_col : 78);

    int win_w = (COLS > 56) ? 54 : (COLS - 2);
    int win_h = 10;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 15;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    /* Focus stops: 0 = Checkbox, 1 = Wrap Column, 2 = [ OK ], 3 = [ Cancel ] */
    int focus = 0;
    bool confirmed = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Text Wrapping (Ctrl+W) ", true);

        ui_draw_field_label(win_y + 2, colon_x, "Auto-Wrap");
        ui_draw_checkbox(win_y + 2, field_x, field_w,
                         wrap_enabled ? "Enabled (wrap lines)" : "Disabled (no wrap)",
                         wrap_enabled, focus == 0);

        ui_draw_field_label(win_y + 4, colon_x, "Wrap Column");
        ui_draw_text_field(win_y + 4, field_x, field_w,
                           wrap_enabled ? col_buf : "(off)",
                           focus == 1, false);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvaddstr(win_y + 6, win_x + 3, "Default: 78 cols (20..500, or uncheck to turn off)");

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 2) ? 0 : ((focus == 3) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) break;
        if (ch == '\t') {
            focus = (focus + 1) % 4;
            if (!wrap_enabled && focus == 1) focus = 2;
            continue;
        }
        if (ch == KEY_BTAB) {
            focus = (focus + 3) % 4;
            if (!wrap_enabled && focus == 1) focus = 0;
            continue;
        }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 2) {
                    focus = 0;
                    wrap_enabled = !wrap_enabled;
                } else if (mev.y == win_y + 4 && wrap_enabled) {
                    focus = 1;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            if (ch == ' ') {
                wrap_enabled = !wrap_enabled;
            } else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = wrap_enabled ? 1 : 2;
            }
        } else if (focus == 1) {
            size_t len = strlen(col_buf);
            if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                if (len > 0) col_buf[len - 1] = '\0';
            } else if (ch == KEY_UP) {
                focus = 0;
            } else if (ch == KEY_DOWN) {
                focus = 2;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                confirmed = true;
                break;
            } else if (ch >= '0' && ch <= '9' && len + 1 < sizeof(col_buf)) {
                col_buf[len] = (char)ch;
                col_buf[len + 1] = '\0';
            }
        } else if (focus == 2) {
            if (ch == KEY_LEFT || ch == KEY_UP) focus = wrap_enabled ? 1 : 0;
            else if (ch == KEY_RIGHT) focus = 3;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 3) {
            if (ch == KEY_LEFT) focus = 2;
            else if (ch == KEY_UP) focus = wrap_enabled ? 1 : 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                break;
            }
        }
    }

    if (confirmed) {
        int parsed = atoi(col_buf);
        if (!wrap_enabled || parsed <= 0) {
            gt_editor_set_wrap_col(0);
            ui_status_set(UI_STATUS_INFO, "Text wrapping disabled (Ctrl+W to configure).");
        } else {
            gt_editor_set_wrap_col(parsed);
            ui_status_set(UI_STATUS_SUCCESS,
                          "Text wrapping set to %d columns (Ctrl+W to configure).",
                          s_ed.wrap_col);
        }
    }
}

bool gt_editor_set_text(const char *text, size_t len)
{
    free_all_lines();
    s_ed.cur_row = 0;
    s_ed.cur_col_byte = 0;
    s_ed.scroll_row = 0;
    s_ed.scroll_col = 0;

    if (!text || len == 0) {
        bool ok = insert_line_at(0, "", 0);
        s_ed.is_initialized = ok;
        s_ed.is_modified = false;
        return ok;
    }

    size_t start = 0;
    for (size_t i = 0; i < len; i++) {
        if (text[i] == '\n') {
            size_t seg_len = i - start;
            if (seg_len > 0 && text[start + seg_len - 1] == '\r') {
                seg_len--;
            }
            if (!insert_line_at(s_ed.line_count, text + start, seg_len)) {
                return false;
            }
            start = i + 1;
        }
    }

    /* Handle final line segment if text did not end with '\n', or if empty */
    if (start < len) {
        size_t seg_len = len - start;
        if (seg_len > 0 && text[start + seg_len - 1] == '\r') {
            seg_len--;
        }
        if (!insert_line_at(s_ed.line_count, text + start, seg_len)) {
            return false;
        }
    } else if (s_ed.line_count == 0) {
        if (!insert_line_at(0, "", 0)) {
            return false;
        }
    }

    s_ed.is_initialized = true;
    s_ed.is_modified = false;
    return true;
}

char *gt_editor_get_text(size_t *out_len)
{
    ensure_init();
    size_t total = 0;
    for (int i = 0; i < s_ed.line_count; i++) {
        total += strlen(s_ed.lines[i]) + 1; /* +1 for '\n' */
    }

    char *buf = (char *)malloc(total + 1);
    if (!buf) {
        if (out_len) *out_len = 0;
        return NULL;
    }

    size_t pos = 0;
    for (int i = 0; i < s_ed.line_count; i++) {
        size_t l = strlen(s_ed.lines[i]);
        memcpy(buf + pos, s_ed.lines[i], l);
        pos += l;
        /* Append newline after every line except a sole empty line */
        if (s_ed.line_count > 1 || l > 0) {
            buf[pos++] = '\n';
        }
    }
    buf[pos] = '\0';
    if (out_len) *out_len = pos;
    return buf;
}

bool gt_editor_load_file(const char *filepath)
{
    if (!filepath || filepath[0] == '\0') return false;
    FILE *fp = fopen(filepath, "rb");
    if (!fp) return false;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long fsize = ftell(fp);
    if (fsize < 0) {
        fclose(fp);
        return false;
    }
    rewind(fp);

    char *raw = (char *)malloc((size_t)fsize + 1);
    if (!raw) {
        fclose(fp);
        return false;
    }

    size_t nread = fread(raw, 1, (size_t)fsize, fp);
    fclose(fp);
    raw[nread] = '\0';

    bool ok = gt_editor_set_text(raw, nread);
    free(raw);

    if (ok) {
        snprintf(s_ed.filepath, sizeof(s_ed.filepath), "%s", filepath);
        s_ed.is_modified = false;
        const char *dot = strrchr(filepath, '.');
        if (dot && (strcasecmp(dot, ".md") == 0 ||
                    strcasecmp(dot, ".markdown") == 0 ||
                    strcasecmp(dot, ".mkd") == 0)) {
            s_ed.markdown_mode = true;
        } else {
            s_ed.markdown_mode = false;
        }
    }
    return ok;
}

bool gt_editor_save_file(const char *filepath)
{
    if (!filepath || filepath[0] == '\0') return false;
    size_t len = 0;
    char *text = gt_editor_get_text(&len);
    if (!text) return false;

    FILE *fp = fopen(filepath, "wb");
    if (!fp) {
        free(text);
        return false;
    }

    size_t written = (len > 0) ? fwrite(text, 1, len, fp) : 0;
    fclose(fp);
    free(text);

    if (written != len) {
        return false;
    }

    snprintf(s_ed.filepath, sizeof(s_ed.filepath), "%s", filepath);
    s_ed.is_modified = false;
    return true;
}

/* ==========================================================================
 * Interactive Menu & Toolbar Actions
 * ========================================================================== */

void gt_editor_action_new(void)
{
    if (!gt_editor_confirm_discard("Start a new empty message?")) {
        ui_status_set(UI_STATUS_INFO, "New message cancelled (unsaved changes kept).");
        return;
    }
    gt_editor_init();
    s_ed.is_open = true;
    ui_status_set(UI_STATUS_INFO,
                  "New Markdown message buffer opened. Type text or press Ctrl+R to Encrypt.");
}

void gt_editor_action_open(void)
{
    if (!gt_editor_confirm_discard("Open another file and replace current buffer?")) {
        ui_status_set(UI_STATUS_INFO, "Open file cancelled (unsaved changes kept).");
        return;
    }
    char *path = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                     "Open Markdown / PGP Message File", "*", "");
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Open file cancelled.");
        return;
    }

    if (gt_editor_load_file(path)) {
        s_ed.is_open = true;
        ui_status_set(UI_STATUS_SUCCESS, "Loaded %s (%d lines).", path, s_ed.line_count);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Failed to read file: %s", path);
    }
    free(path);
}

void gt_editor_action_save(void)
{
    ensure_init();
    /* Suggest .asc for PGP armor, .md when in Markdown mode, otherwise .txt (default) */
    const char *def_name = s_ed.markdown_mode ? "message.md" : "message.txt";
    if (s_ed.filepath[0] != '\0') {
        const char *slash = strrchr(s_ed.filepath, '/');
        def_name = slash ? (slash + 1) : s_ed.filepath;
    } else if (s_ed.line_count > 0 &&
               strncmp(s_ed.lines[0], "-----BEGIN PGP ", 15) == 0) {
        def_name = "message.asc";
    }

    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE,
                                     "Save Message / PGP Output", "*", def_name);
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Save cancelled.");
        return;
    }

    if (gt_editor_save_file(path)) {
        ui_status_set(UI_STATUS_SUCCESS, "Saved %d lines to %s", s_ed.line_count, path);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Failed to write file: %s", path);
    }
    free(path);
}

/* ==========================================================================
 * Selection Range & Clipboard Operations
 * ========================================================================== */

static void normalize_selection(int *r1, size_t *c1, int *r2, size_t *c2)
{
    if (s_ed.mark_row < s_ed.cur_row ||
        (s_ed.mark_row == s_ed.cur_row && s_ed.mark_col_byte <= s_ed.cur_col_byte)) {
        *r1 = s_ed.mark_row;
        *c1 = s_ed.mark_col_byte;
        *r2 = s_ed.cur_row;
        *c2 = s_ed.cur_col_byte;
    } else {
        *r1 = s_ed.cur_row;
        *c1 = s_ed.cur_col_byte;
        *r2 = s_ed.mark_row;
        *c2 = s_ed.mark_col_byte;
    }
    if (*r1 < 0) *r1 = 0;
    if (*r2 >= s_ed.line_count) *r2 = s_ed.line_count - 1;
    size_t l1 = strlen(s_ed.lines[*r1]);
    size_t l2 = strlen(s_ed.lines[*r2]);
    if (*c1 > l1) *c1 = l1;
    if (*c2 > l2) *c2 = l2;
}

static bool is_pos_selected(int row, size_t byte_idx)
{
    if (!s_ed.has_selection) return false;
    int r1, r2;
    size_t c1, c2;
    normalize_selection(&r1, &c1, &r2, &c2);
    if (r1 == r2 && c1 == c2) return false;

    if (row > r1 && row < r2) return true;
    if (row == r1 && row == r2) return (byte_idx >= c1 && byte_idx < c2);
    if (row == r1 && row < r2) return (byte_idx >= c1);
    if (row > r1 && row == r2) return (byte_idx < c2);
    return false;
}

static void insert_multiline_at_cursor(const char *str);
static bool delete_selection(void);

char *gt_editor_get_selected_text(size_t *out_len)
{
    if (out_len) *out_len = 0;
    ensure_init();
    if (!s_ed.has_selection) return NULL;

    int r1, r2;
    size_t c1, c2;
    normalize_selection(&r1, &c1, &r2, &c2);
    if (r1 == r2 && c1 == c2) return NULL;

    size_t total = 0;
    if (r1 == r2) {
        total = c2 - c1;
    } else {
        total = strlen(s_ed.lines[r1]) - c1 + 1;
        for (int r = r1 + 1; r < r2; r++) {
            total += strlen(s_ed.lines[r]) + 1;
        }
        total += c2;
    }

    char *buf = (char *)malloc(total + 1);
    if (!buf) return NULL;

    size_t pos = 0;
    if (r1 == r2) {
        memcpy(buf, s_ed.lines[r1] + c1, c2 - c1);
        pos = c2 - c1;
    } else {
        size_t part1 = strlen(s_ed.lines[r1]) - c1;
        memcpy(buf + pos, s_ed.lines[r1] + c1, part1);
        pos += part1;
        buf[pos++] = '\n';

        for (int r = r1 + 1; r < r2; r++) {
            size_t rlen = strlen(s_ed.lines[r]);
            memcpy(buf + pos, s_ed.lines[r], rlen);
            pos += rlen;
            buf[pos++] = '\n';
        }

        memcpy(buf + pos, s_ed.lines[r2], c2);
        pos += c2;
    }
    buf[pos] = '\0';
    if (out_len) *out_len = pos;
    return buf;
}

bool gt_editor_replace_selection(const char *text, size_t len)
{
    ensure_init();
    if (!s_ed.has_selection) return false;
    push_undo_snapshot();
    if (!delete_selection()) return false;

    if (text && len > 0) {
        char *tmp = (char *)malloc(len + 1);
        if (!tmp) return false;
        memcpy(tmp, text, len);
        tmp[len] = '\0';
        insert_multiline_at_cursor(tmp);
        free(tmp);
    }
    s_ed.is_modified = true;
    return true;
}

static bool copy_selection_to_clipboard(void)
{
    char *buf = gt_editor_get_selected_text(NULL);
    if (!buf) return false;
    free(s_ed.clipboard);
    s_ed.clipboard = buf;
    return true;
}

static bool delete_selection(void)
{
    if (!s_ed.has_selection) return false;
    int r1, r2;
    size_t c1, c2;
    normalize_selection(&r1, &c1, &r2, &c2);
    if (r1 == r2 && c1 == c2) {
        s_ed.has_selection = false;
        s_ed.mark_active = false;
        return false;
    }

    if (r1 == r2) {
        erase_bytes_in_line(r1, c1, c2 - c1);
    } else {
        size_t rem2_len = strlen(s_ed.lines[r2] + c2);
        char *joined = (char *)malloc(c1 + rem2_len + 1);
        if (joined) {
            memcpy(joined, s_ed.lines[r1], c1);
            memcpy(joined + c1, s_ed.lines[r2] + c2, rem2_len);
            joined[c1 + rem2_len] = '\0';
            free(s_ed.lines[r1]);
            s_ed.lines[r1] = joined;
        }
        for (int i = 0; i < (r2 - r1); i++) {
            remove_line_at(r1 + 1);
        }
    }

    s_ed.cur_row = r1;
    s_ed.cur_col_byte = c1;
    s_ed.has_selection = false;
    s_ed.mark_active = false;
    s_ed.is_modified = true;
    return true;
}

void gt_editor_set_mark(void)
{
    ensure_init();
    s_ed.mark_row = s_ed.cur_row;
    s_ed.mark_col_byte = s_ed.cur_col_byte;
    s_ed.mark_active = true;
    s_ed.has_selection = true;
    ui_status_set(UI_STATUS_INFO, "Mark set. Move cursor or use Shift+Arrows to select.");
}

void gt_editor_clear_mark(void)
{
    s_ed.has_selection = false;
    s_ed.mark_active = false;
    s_ed.mouse_dragging = false;
    ui_status_set(UI_STATUS_INFO, "Mark cleared.");
}

void gt_editor_select_all(void)
{
    ensure_init();
    s_ed.mark_row = 0;
    s_ed.mark_col_byte = 0;
    s_ed.cur_row = s_ed.line_count - 1;
    s_ed.cur_col_byte = strlen(s_ed.lines[s_ed.cur_row]);
    s_ed.mark_active = false;
    s_ed.mouse_dragging = false;
    s_ed.has_selection = (s_ed.cur_row > 0 || s_ed.cur_col_byte > 0);
    if (s_ed.has_selection) {
        ui_status_set(UI_STATUS_INFO, "Selected all text (%d line%s).",
                      s_ed.line_count, s_ed.line_count == 1 ? "" : "s");
    } else {
        ui_status_set(UI_STATUS_INFO, "Buffer is empty.");
    }
}

bool gt_editor_has_selection(void)
{
    return s_ed.has_selection;
}

/**
 * @brief Write data to stdin of an external clipboard helper (wl-copy, xclip, xsel).
 *
 * Redirects child stdout/stderr to /dev/null so background clipboard daemons
 * never corrupt ncurses output or hold terminal pipes open.
 */
static bool pipe_to_clipboard_cmd(const char *const argv[], const char *data, size_t len)
{
    int pfd[2];
    if (pipe(pfd) != 0) {
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return false;
    }

    if (pid == 0) {
        dup2(pfd[0], STDIN_FILENO);
        close(pfd[0]);
        close(pfd[1]);

        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO) {
                close(devnull);
            }
        }
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }

    close(pfd[0]);
    void (*prev_pipe)(int) = signal(SIGPIPE, SIG_IGN);
    size_t sent = 0;
    while (sent < len) {
        ssize_t nw = write(pfd[1], data + sent, len - sent);
        if (nw < 0) {
            if (errno == EINTR) continue;
            break;
        }
        sent += (size_t)nw;
    }
    close(pfd[1]);
    signal(SIGPIPE, prev_pipe);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) break;
    }
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

/**
 * @brief Emit an OSC 52 terminal clipboard escape sequence (works locally & over SSH).
 */
static void emit_osc52_clipboard(const char *data, size_t len)
{
    if (!isatty(STDOUT_FILENO) || !data || len == 0) {
        return;
    }
    /* Cap payload at 64 KiB to stay safely within terminal OSC 52 limits */
    if (len > 65536) {
        len = 65536;
    }

    static const char b64[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t b64_len = ((len + 2) / 3) * 4;
    size_t total = 7 + b64_len + 1; /* "\033]52;c;" + b64 + "\007" */
    char *seq = (char *)malloc(total);
    if (!seq) {
        return;
    }

    size_t pos = 0;
    memcpy(seq, "\033]52;c;", 7);
    pos = 7;

    for (size_t i = 0; i < len; i += 3) {
        unsigned int v = ((unsigned int)(unsigned char)data[i]) << 16;
        if (i + 1 < len) v |= ((unsigned int)(unsigned char)data[i + 1]) << 8;
        if (i + 2 < len) v |= (unsigned int)(unsigned char)data[i + 2];

        seq[pos++] = b64[(v >> 18) & 0x3F];
        seq[pos++] = b64[(v >> 12) & 0x3F];
        seq[pos++] = (i + 1 < len) ? b64[(v >> 6) & 0x3F] : '=';
        seq[pos++] = (i + 2 < len) ? b64[v & 0x3F] : '=';
    }
    seq[pos++] = '\007';

    ssize_t nw = write(STDOUT_FILENO, seq, pos);
    (void)nw;
    free(seq);
}

/**
 * @brief Synchronize copied/cut text to the OS system clipboard (Wayland, X11, OSC 52).
 */
static void sync_to_system_clipboard(const char *text)
{
    if (!text || text[0] == '\0') {
        return;
    }
    if (getenv("GT_NO_SYS_CLIPBOARD") != NULL) {
        return;
    }
    /* Skip external clipboard sync during headless/non-interactive unit tests */
    if (!isatty(STDIN_FILENO) && !isatty(STDOUT_FILENO)) {
        return;
    }

    size_t len = strlen(text);
    bool synced_native = false;

    const char *wl = getenv("WAYLAND_DISPLAY");
    if (wl && wl[0] != '\0') {
        const char *wl_argv[] = { "wl-copy", NULL };
        synced_native = pipe_to_clipboard_cmd(wl_argv, text, len);
    }

    if (!synced_native) {
        const char *disp = getenv("DISPLAY");
        if (disp && disp[0] != '\0') {
            const char *xclip_argv[] = { "xclip", "-selection", "clipboard", "-in", NULL };
            synced_native = pipe_to_clipboard_cmd(xclip_argv, text, len);
            if (!synced_native) {
                const char *xsel_argv[] = { "xsel", "--clipboard", "--input", NULL };
                synced_native = pipe_to_clipboard_cmd(xsel_argv, text, len);
            }
        }
    }

    /* Always also emit OSC 52 on interactive TTYs (covers SSH / modern terminals) */
    emit_osc52_clipboard(text, len);
}

void gt_editor_action_cut(void)
{
    ensure_init();
    push_undo_snapshot();
    if (s_ed.has_selection && copy_selection_to_clipboard()) {
        sync_to_system_clipboard(s_ed.clipboard);
        delete_selection();
        ui_status_set(UI_STATUS_SUCCESS, "Cut selection to clipboard.");
        return;
    }

    /* Fallback: cut current line */
    const char *line = s_ed.lines[s_ed.cur_row];
    free(s_ed.clipboard);
    size_t len = strlen(line);
    s_ed.clipboard = (char *)malloc(len + 2);
    if (s_ed.clipboard) {
        memcpy(s_ed.clipboard, line, len);
        s_ed.clipboard[len] = '\n';
        s_ed.clipboard[len + 1] = '\0';
        sync_to_system_clipboard(s_ed.clipboard);
    }

    remove_line_at(s_ed.cur_row);
    size_t new_len = strlen(s_ed.lines[s_ed.cur_row]);
    if (s_ed.cur_col_byte > new_len) {
        s_ed.cur_col_byte = new_len;
    }
    s_ed.is_modified = true;
    ui_status_set(UI_STATUS_INFO, "Cut line %d to clipboard.", s_ed.cur_row + 1);
}

void gt_editor_action_copy(void)
{
    ensure_init();
    if (s_ed.has_selection && copy_selection_to_clipboard()) {
        s_ed.has_selection = false;
        s_ed.mark_active = false;
        sync_to_system_clipboard(s_ed.clipboard);
        ui_status_set(UI_STATUS_SUCCESS, "Copied selection to clipboard.");
        return;
    }

    /* Fallback: copy current line */
    const char *line = s_ed.lines[s_ed.cur_row];
    free(s_ed.clipboard);
    size_t len = strlen(line);
    s_ed.clipboard = (char *)malloc(len + 2);
    if (s_ed.clipboard) {
        memcpy(s_ed.clipboard, line, len);
        s_ed.clipboard[len] = '\n';
        s_ed.clipboard[len + 1] = '\0';
        sync_to_system_clipboard(s_ed.clipboard);
    }
    ui_status_set(UI_STATUS_INFO, "Copied line %d to clipboard.", s_ed.cur_row + 1);
}

/**
 * @brief Insert a multi-line UTF-8 string at the current cursor position.
 */
static void insert_multiline_at_cursor(const char *str)
{
    if (!str || str[0] == '\0') return;
    const char *p = str;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t chunk_len = nl ? (size_t)(nl - p) : strlen(p);
        if (chunk_len > 0 && p[chunk_len - 1] == '\r') {
            chunk_len--;
        }
        if (chunk_len > 0) {
            if (insert_bytes_in_line(s_ed.cur_row, s_ed.cur_col_byte, p, chunk_len)) {
                s_ed.cur_col_byte += chunk_len;
                s_ed.is_modified = true;
            }
        }
        if (nl) {
            split_current_line();
            p = nl + 1;
        } else {
            break;
        }
    }
}

void gt_editor_action_paste(void)
{
    ensure_init();
    if (!s_ed.clipboard || s_ed.clipboard[0] == '\0') {
        ui_status_set(UI_STATUS_WARN, "Clipboard is empty.");
        return;
    }
    push_undo_snapshot();
    if (s_ed.has_selection) {
        delete_selection();
    }
    insert_multiline_at_cursor(s_ed.clipboard);
    ui_status_set(UI_STATUS_SUCCESS, "Pasted from clipboard.");
}

void gt_editor_action_kill_line(void)
{
    ensure_init();
    push_undo_snapshot();
    if (s_ed.has_selection && copy_selection_to_clipboard()) {
        sync_to_system_clipboard(s_ed.clipboard);
        delete_selection();
        ui_status_set(UI_STATUS_INFO, "Killed selection.");
        return;
    }

    const char *line = s_ed.lines[s_ed.cur_row];
    size_t len = strlen(line);
    if (s_ed.cur_col_byte < len) {
        /* Kill from cursor to end of line */
        free(s_ed.clipboard);
        s_ed.clipboard = strdup(line + s_ed.cur_col_byte);
        sync_to_system_clipboard(s_ed.clipboard);
        s_ed.lines[s_ed.cur_row][s_ed.cur_col_byte] = '\0';
        s_ed.is_modified = true;
        ui_status_set(UI_STATUS_INFO, "Killed to end of line.");
    } else if (s_ed.cur_row + 1 < s_ed.line_count) {
        /* At end of line: kill newline (join with next line) */
        free(s_ed.clipboard);
        s_ed.clipboard = strdup("\n");
        join_with_next_line(s_ed.cur_row);
        s_ed.is_modified = true;
        ui_status_set(UI_STATUS_INFO, "Killed newline.");
    } else if (s_ed.cur_col_byte == 0 && len == 0 && s_ed.line_count > 1) {
        /* Empty line: remove it */
        free(s_ed.clipboard);
        s_ed.clipboard = strdup("\n");
        remove_line_at(s_ed.cur_row);
        s_ed.is_modified = true;
        ui_status_set(UI_STATUS_INFO, "Killed line.");
    }
}

void gt_editor_action_yank(void)
{
    gt_editor_action_paste();
}

void gt_editor_action_undo(void)
{
    ensure_init();
    if (s_ed.undo_count <= 0) {
        ui_status_set(UI_STATUS_INFO, "Nothing to undo.");
        return;
    }
    push_snap(s_ed.redo_stack, &s_ed.redo_count);
    gt_editor_snap_t snap = s_ed.undo_stack[--s_ed.undo_count];
    s_ed.undo_stack[s_ed.undo_count].text = NULL;
    restore_snap(&snap);
    free(snap.text);
    ui_status_set(UI_STATUS_INFO, "Undo (%d step%s left).",
                  s_ed.undo_count, s_ed.undo_count == 1 ? "" : "s");
}

void gt_editor_action_redo(void)
{
    ensure_init();
    if (s_ed.redo_count <= 0) {
        ui_status_set(UI_STATUS_INFO, "Nothing to redo.");
        return;
    }
    push_snap(s_ed.undo_stack, &s_ed.undo_count);
    gt_editor_snap_t snap = s_ed.redo_stack[--s_ed.redo_count];
    s_ed.redo_stack[s_ed.redo_count].text = NULL;
    restore_snap(&snap);
    free(snap.text);
    ui_status_set(UI_STATUS_INFO, "Redo (%d step%s left).",
                  s_ed.redo_count, s_ed.redo_count == 1 ? "" : "s");
}

void gt_editor_action_clear(void)
{
    free_all_lines();
    insert_line_at(0, "", 0);
    s_ed.cur_row = 0;
    s_ed.cur_col_byte = 0;
    s_ed.scroll_row = 0;
    s_ed.scroll_col = 0;
    s_ed.is_modified = true;
    ui_status_set(UI_STATUS_INFO, "Editor buffer cleared.");
}

/* ==========================================================================
 * Markdown & OpenPGP Syntax Highlighting Engine
 * ========================================================================== */

gt_md_line_kind_t gt_editor_classify_md_line(const char *line, bool in_code_fence)
{
    if (!line) {
        return in_code_fence ? GT_MD_LINE_CODE_BODY : GT_MD_LINE_NORMAL;
    }

    /* Skip up to 3 leading spaces per CommonMark block rules */
    const char *p = line;
    int lead = 0;
    while (*p == ' ' && lead < 3) {
        p++;
        lead++;
    }

    /* 1. Fenced code block delimiter (``` or ~~~) opens or closes fence */
    if (strncmp(p, "```", 3) == 0 || strncmp(p, "~~~", 3) == 0) {
        return GT_MD_LINE_CODE_FENCE;
    }

    /* 2. Lines inside an active code fence are literal code body */
    if (in_code_fence) {
        return GT_MD_LINE_CODE_BODY;
    }

    /* 3. OpenPGP ASCII-Armor header / footer banners */
    if (strncmp(line, "-----BEGIN PGP ", 15) == 0 ||
        strncmp(line, "-----END PGP ", 13) == 0) {
        return GT_MD_LINE_PGP_HEADER;
    }

    /* 4. ATX Headings: 1..6 '#' characters followed by space or end-of-line */
    if (*p == '#') {
        int hashes = 0;
        while (p[hashes] == '#' && hashes <= 6) {
            hashes++;
        }
        if (hashes >= 1 && hashes <= 6 && (p[hashes] == ' ' || p[hashes] == '\0')) {
            return GT_MD_LINE_HEADING;
        }
    }

    /* 5. Thematic Horizontal Rules: 3+ matching '-', '*', or '_' (plus optional spaces) */
    if (*p == '-' || *p == '*' || *p == '_') {
        char rule_ch = *p;
        int count = 0;
        bool valid_rule = true;
        for (const char *r = p; *r != '\0'; r++) {
            if (*r == rule_ch) {
                count++;
            } else if (*r != ' ') {
                valid_rule = false;
                break;
            }
        }
        if (valid_rule && count >= 3) {
            return GT_MD_LINE_HRULE;
        }
    }

    /* 6. Blockquotes: optional indentation followed by '>' */
    const char *q = line;
    while (*q == ' ' || *q == '\t') q++;
    if (*q == '>') {
        return GT_MD_LINE_BLOCKQUOTE;
    }

    /* 7. Unordered (-, *, +) and Ordered (1. / 1)) Lists */
    if ((*q == '-' || *q == '*' || *q == '+') && q[1] == ' ') {
        return GT_MD_LINE_LIST;
    }
    if (isdigit((unsigned char)*q)) {
        const char *d = q;
        int digits = 0;
        while (isdigit((unsigned char)*d) && digits < 9) {
            d++;
            digits++;
        }
        if ((*d == '.' || *d == ')') && d[1] == ' ') {
            return GT_MD_LINE_LIST;
        }
    }

    return GT_MD_LINE_NORMAL;
}

/**
 * @brief Compute character-by-character ncurses attributes for a single UTF-8 line.
 *
 * Populates @p byte_attrs (length @p len) with explicit COLOR_PAIR | A_* masks
 * for block and inline Markdown constructs (`code`, **bold**, *italic*, [link](url)).
 */
static void compute_md_line_attrs(const char *line, size_t len,
                                  gt_md_line_kind_t kind, attr_t *byte_attrs)
{
    attr_t base_attr = COLOR_PAIR(UI_COLOR_PAIR_WINDOW);

    switch (kind) {
        case GT_MD_LINE_HEADING: {
            base_attr = COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD;
            for (size_t i = 0; i < len; i++) byte_attrs[i] = base_attr;
            /* Accent leading '#' markers in active gold/amber */
            size_t i = 0;
            while (i < len && (line[i] == ' ' || line[i] == '#')) {
                if (line[i] == '#') {
                    byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD;
                }
                i++;
            }
            return;
        }

        case GT_MD_LINE_CODE_FENCE:
            for (size_t i = 0; i < len; i++) {
                byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD;
            }
            return;

        case GT_MD_LINE_CODE_BODY:
            for (size_t i = 0; i < len; i++) {
                byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_CMDBAR);
            }
            return;

        case GT_MD_LINE_BLOCKQUOTE:
            for (size_t i = 0; i < len; i++) {
                byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_STATUS_OK);
            }
            for (size_t i = 0; i < len; i++) {
                if (line[i] == '>') {
                    byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD;
                } else if (line[i] != ' ' && line[i] != '\t') {
                    break;
                }
            }
            return;

        case GT_MD_LINE_HRULE:
            for (size_t i = 0; i < len; i++) {
                byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_BORDER) | A_BOLD;
            }
            return;

        case GT_MD_LINE_PGP_HEADER:
            for (size_t i = 0; i < len; i++) {
                byte_attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_STATUS_OK) | A_BOLD;
            }
            return;

        case GT_MD_LINE_LIST:
        case GT_MD_LINE_NORMAL:
        default:
            break;
    }

    /* Default prose fill */
    for (size_t i = 0; i < len; i++) {
        byte_attrs[i] = base_attr;
    }

    size_t scan = 0;

    /* For list items, highlight bullet/number and optional [x]/[ ] checkbox */
    if (kind == GT_MD_LINE_LIST) {
        while (scan < len && (line[scan] == ' ' || line[scan] == '\t')) scan++;
        size_t marker_start = scan;
        if (scan < len && (line[scan] == '-' || line[scan] == '*' || line[scan] == '+')) {
            scan++;
        } else {
            while (scan < len && isdigit((unsigned char)line[scan])) scan++;
            if (scan < len && (line[scan] == '.' || line[scan] == ')')) scan++;
        }
        for (size_t k = marker_start; k < scan; k++) {
            byte_attrs[k] = COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD;
        }
        if (scan < len && line[scan] == ' ') scan++;
        /* Task list checkbox: [ ] or [x] / [X] */
        if (scan + 3 <= len && line[scan] == '[' &&
            (line[scan + 1] == ' ' || line[scan + 1] == 'x' || line[scan + 1] == 'X') &&
            line[scan + 2] == ']') {
            attr_t cb_attr = (line[scan + 1] == ' ')
                             ? (COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD)
                             : (COLOR_PAIR(UI_COLOR_PAIR_STATUS_OK) | A_BOLD);
            byte_attrs[scan]     = cb_attr;
            byte_attrs[scan + 1] = cb_attr;
            byte_attrs[scan + 2] = cb_attr;
            scan += 3;
        }
    }

    /* Inline Markdown span scanner: `code`, **bold**, __bold__, *italic*, [text](url) */
    while (scan < len) {
        /* 1. Inline `code` span */
        if (line[scan] == '`') {
            const char *end = strchr(line + scan + 1, '`');
            if (end) {
                size_t end_idx = (size_t)(end - line);
                for (size_t k = scan; k <= end_idx; k++) {
                    byte_attrs[k] = COLOR_PAIR(UI_COLOR_PAIR_CMDBAR) | A_BOLD;
                }
                scan = end_idx + 1;
                continue;
            }
        }

        /* 2. Strong emphasis **bold** or __bold__ */
        if (scan + 3 < len &&
            ((line[scan] == '*' && line[scan + 1] == '*') ||
             (line[scan] == '_' && line[scan + 1] == '_'))) {
            char delim[3] = { line[scan], line[scan + 1], '\0' };
            const char *end = strstr(line + scan + 2, delim);
            if (end && end > line + scan + 2) {
                size_t end_idx = (size_t)(end - line) + 1;
                for (size_t k = scan; k <= end_idx; k++) {
                    byte_attrs[k] = COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD;
                }
                scan = end_idx + 1;
                continue;
            }
        }

        /* 3. Emphasis *italic* (non-space right after opening '*') */
        if (line[scan] == '*' && scan + 2 < len && line[scan + 1] != ' ' && line[scan + 1] != '*') {
            const char *end = strchr(line + scan + 1, '*');
            if (end && end > line + scan + 1) {
                size_t end_idx = (size_t)(end - line);
                for (size_t k = scan; k <= end_idx; k++) {
                    byte_attrs[k] = COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_UNDERLINE;
                }
                scan = end_idx + 1;
                continue;
            }
        }

        /* 4. Markdown Link [label](url) */
        if (line[scan] == '[') {
            const char *close_b = strchr(line + scan + 1, ']');
            if (close_b && close_b[1] == '(') {
                const char *close_p = strchr(close_b + 2, ')');
                if (close_p) {
                    size_t mid_idx = (size_t)(close_b - line);
                    size_t end_idx = (size_t)(close_p - line);
                    for (size_t k = scan; k <= mid_idx; k++) {
                        byte_attrs[k] = COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_UNDERLINE;
                    }
                    for (size_t k = mid_idx + 1; k <= end_idx; k++) {
                        byte_attrs[k] = COLOR_PAIR(UI_COLOR_PAIR_CMDBAR);
                    }
                    scan = end_idx + 1;
                    continue;
                }
            }
        }

        scan++;
    }
}

/* ==========================================================================
 * Viewport Geometry, Rendering & Cursor Placement
 * ========================================================================== */

/**
 * @brief Compute inner text area coordinates and dimensions from @p layout.
 */
static void get_editor_viewport(const ui_layout_t *layout,
                                int *out_text_y, int *out_text_x,
                                int *out_text_h, int *out_text_w,
                                int *out_gutter_w)
{
    int top = layout->client_top;
    int h   = layout->client_height;
    int w   = layout->cols;

    int gutter = layout->is_full_featured ? 6 : 0; /* "1234│ " */
    bool show_ruler = (h >= 6);
    int text_y = top + 1 + (show_ruler ? 1 : 0);
    int text_h = h - 2 - (show_ruler ? 1 : 0); /* Top border + optional ruler + bottom bar */
    if (text_h < 1) text_h = 1;

    int text_x = 1 + gutter;
    int text_w = w - 2 - gutter;
    if (text_w < 4) text_w = 4;

    *out_text_y   = text_y;
    *out_text_x   = text_x;
    *out_text_h   = text_h;
    *out_text_w   = text_w;
    *out_gutter_w = gutter;
}

/**
 * @brief Keep cursor inside visible vertical and horizontal scroll bounds.
 */
static void clamp_editor_scroll(const ui_layout_t *layout)
{
    if (!layout) return;
    int text_y, text_x, text_h, text_w, gutter_w;
    get_editor_viewport(layout, &text_y, &text_x, &text_h, &text_w, &gutter_w);
    (void)text_y; (void)text_x; (void)gutter_w;

    if (s_ed.cur_row < 0) s_ed.cur_row = 0;
    if (s_ed.cur_row >= s_ed.line_count) s_ed.cur_row = s_ed.line_count - 1;

    size_t line_len = strlen(s_ed.lines[s_ed.cur_row]);
    if (s_ed.cur_col_byte > line_len) s_ed.cur_col_byte = line_len;

    if (s_ed.cur_row < s_ed.scroll_row) {
        s_ed.scroll_row = s_ed.cur_row;
    }
    if (s_ed.cur_row >= s_ed.scroll_row + text_h) {
        s_ed.scroll_row = s_ed.cur_row - text_h + 1;
    }
    if (s_ed.scroll_row < 0) s_ed.scroll_row = 0;

    int cur_disp_col = byte_to_display_col(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
    if (cur_disp_col < s_ed.scroll_col) {
        s_ed.scroll_col = cur_disp_col;
    }
    if (cur_disp_col >= s_ed.scroll_col + text_w) {
        s_ed.scroll_col = cur_disp_col - text_w + 1;
    }
    if (s_ed.scroll_col < 0) s_ed.scroll_col = 0;
}

void gt_editor_render(const ui_layout_t *layout)
{
    if (!s_ed.is_open || !layout || layout->client_height <= 0) {
        return;
    }
    ensure_init();
    clamp_editor_scroll(layout);

    int top = layout->client_top;
    int h   = layout->client_height;
    int w   = layout->cols;

    /* 1. Draw UEI-tema active framed window */
    const char *fname = s_ed.markdown_mode ? "[Untitled.md]" : "[Untitled.txt]";
    if (s_ed.filepath[0] != '\0') {
        const char *slash = strrchr(s_ed.filepath, '/');
        fname = slash ? (slash + 1) : s_ed.filepath;
    }

    char title_buf[192];
    snprintf(title_buf, sizeof(title_buf), " %s - %.64s%s ",
             s_ed.markdown_mode ? "Markdown Editor" : "Text Editor",
             fname, s_ed.is_modified ? " [*]" : "");
    ui_draw_framed_box(top, 0, h, w, title_buf, true);

    /* Right-aligned cursor ruler & format/wrap badge on top border */
    if (layout->is_full_featured) {
        int disp_col = byte_to_display_col(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte) + 1;
        char wrap_tag[16];
        if (s_ed.wrap_col > 0) {
            snprintf(wrap_tag, sizeof(wrap_tag), "W:%d", s_ed.wrap_col);
        } else {
            snprintf(wrap_tag, sizeof(wrap_tag), "W:OFF");
        }
        char pos_badge[80];
        snprintf(pos_badge, sizeof(pos_badge), " [%s %s] Ln %d/%d, Col %d ",
                 s_ed.markdown_mode ? "MD" : "TXT", wrap_tag,
                 s_ed.cur_row + 1, s_ed.line_count, disp_col);
        int bx = w - (int)strlen(pos_badge) - 2;
        if (bx > 30) {
            attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
            mvaddstr(top, bx, pos_badge);
        }
    }

    int text_y, text_x, text_h, text_w, gutter_w;
    get_editor_viewport(layout, &text_y, &text_x, &text_h, &text_w, &gutter_w);

    /* 1b. Draw Column Ruler row directly above the text viewport */
    if (h >= 6) {
        int ruler_y = top + 1;
        int cur_disp_col = byte_to_display_col(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);

        if (gutter_w > 0) {
            attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
            mvaddstr(ruler_y, 1, " Col ");
            addch(ACS_VLINE);
        }

        /* Build base ruler string ("....+...10....+...20...") */
        char *rbuf = (char *)malloc((size_t)text_w + 1);
        if (rbuf) {
            for (int i = 0; i < text_w; i++) {
                int col1 = s_ed.scroll_col + i + 1;
                if (col1 % 10 == 0) {
                    rbuf[i] = '|';
                } else if (col1 % 5 == 0) {
                    rbuf[i] = '+';
                } else {
                    rbuf[i] = '.';
                }
            }
            /* Overlay 10-column numbers (10, 20, ..., 70, 80, ...) */
            for (int i = 0; i < text_w; i++) {
                int col1 = s_ed.scroll_col + i + 1;
                if (col1 % 10 == 0) {
                    char num[16];
                    int nlen = snprintf(num, sizeof(num), "%d", col1);
                    int start = i - nlen + 1;
                    if (start >= 0 && start + nlen <= text_w) {
                        memcpy(rbuf + start, num, (size_t)nlen);
                    }
                }
            }

            move(ruler_y, text_x);
            for (int i = 0; i < text_w; i++) {
                int col1 = s_ed.scroll_col + i + 1;
                char ch_out = rbuf[i];
                if (col1 == cur_disp_col + 1) {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
                } else if (s_ed.wrap_col > 0 && col1 == s_ed.wrap_col) {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD);
                    ch_out = 'v';
                } else {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
                }
                addch((unsigned char)ch_out);
            }
            free(rbuf);
        }
    }

    /* 2. Track code-fence state from top of document up to scroll_row */
    bool in_fence = false;
    for (int r = 0; r < s_ed.scroll_row && r < s_ed.line_count; r++) {
        if (gt_editor_classify_md_line(s_ed.lines[r], in_fence) == GT_MD_LINE_CODE_FENCE) {
            in_fence = !in_fence;
        }
    }

    /* 3. Render visible lines with gutter + Markdown syntax highlighting */
    for (int v = 0; v < text_h; v++) {
        int doc_row = s_ed.scroll_row + v;
        int screen_y = text_y + v;

        if (doc_row >= s_ed.line_count) {
            if (gutter_w > 0) {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
                mvaddstr(screen_y, 1, "   ~ ");
                addch(ACS_VLINE);
            }
            attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            mvhline(screen_y, text_x, ' ', text_w);
            continue;
        }

        /* Line number gutter */
        if (gutter_w > 0) {
            attr_t ln_attr = (doc_row == s_ed.cur_row)
                             ? (COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD)
                             : COLOR_PAIR(UI_COLOR_PAIR_BORDER);
            attrset(ln_attr);
            mvprintw(screen_y, 1, "%4d ", doc_row + 1);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
            addch(ACS_VLINE);
        }

        const char *line = s_ed.lines[doc_row];
        size_t len = strlen(line);
        gt_md_line_kind_t kind = GT_MD_LINE_NORMAL;
        if (s_ed.markdown_mode) {
            kind = gt_editor_classify_md_line(line, in_fence);
            if (kind == GT_MD_LINE_CODE_FENCE) {
                in_fence = !in_fence;
            }
        } else if (strncmp(line, "-----BEGIN PGP ", 15) == 0 ||
                   strncmp(line, "-----END PGP ", 13) == 0) {
            kind = GT_MD_LINE_PGP_HEADER;
        }

        /* Clear line interior */
        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvhline(screen_y, text_x, ' ', text_w);

        if (len == 0) {
            continue;
        }

        attr_t stack_attrs[512];
        attr_t *attrs = (len <= 512) ? stack_attrs : (attr_t *)malloc(len * sizeof(attr_t));
        if (!attrs) continue;

        if (s_ed.markdown_mode || kind == GT_MD_LINE_PGP_HEADER) {
            compute_md_line_attrs(line, len, kind, attrs);
        } else {
            for (size_t i = 0; i < len; i++) {
                attrs[i] = COLOR_PAIR(UI_COLOR_PAIR_WINDOW);
            }
        }

        /* Emit UTF-8 codepoints visible inside [scroll_col .. scroll_col + text_w) */
        int cur_col = 0;
        int drawn_cols = 0;
        size_t idx = 0;
        move(screen_y, text_x);

        while (idx < len && drawn_cols < text_w) {
            size_t adv = 0;
            int cw = utf8_char_cols(line + idx, &adv);
            if (adv == 0) break;

            if (cur_col + cw <= s_ed.scroll_col) {
                cur_col += cw;
                idx += adv;
                continue;
            }
            if (drawn_cols + cw > text_w) {
                break;
            }

            if (is_pos_selected(doc_row, idx)) {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
            } else {
                attrset(attrs[idx]);
            }
            addnstr(line + idx, (int)adv);
            cur_col += cw;
            drawn_cols += cw;
            idx += adv;
        }

        if (attrs != stack_attrs) {
            free(attrs);
        }
    }

    /* 4. Render clickable bottom toolbar inside the bottom frame line */
    if (h >= 4) {
        int bar_y = top + h - 1;
        const char *toolbar =
            " [^O]Open [^S]Save [^C]Copy [^X]Cut [^V]Paste [^K]Kill [^Y]Yank [Esc]Close ";
        attrset(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
        char clipped[160];
        gt_utf8_format_col(toolbar, w - 4, false, clipped, sizeof(clipped));
        mvaddstr(bar_y, 2, clipped);
    }

    attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
}

void gt_editor_place_cursor(const ui_layout_t *layout)
{
    if (!s_ed.is_open || !layout || layout->client_height <= 0) {
        return;
    }
    ensure_init();
    clamp_editor_scroll(layout);

    int text_y, text_x, text_h, text_w, gutter_w;
    get_editor_viewport(layout, &text_y, &text_x, &text_h, &text_w, &gutter_w);
    (void)gutter_w;

    int cy = text_y + (s_ed.cur_row - s_ed.scroll_row);
    int disp_col = byte_to_display_col(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
    int cx = text_x + (disp_col - s_ed.scroll_col);

    if (cy < text_y) cy = text_y;
    if (cy >= text_y + text_h) cy = text_y + text_h - 1;
    if (cx < text_x) cx = text_x;
    if (cx >= text_x + text_w) cx = text_x + text_w - 1;

    move(cy, cx);
}

/* ==========================================================================
 * Keyboard & Mouse Input Handling
 * ========================================================================== */

/**
 * @brief Word-wrap the current line whenever its display width exceeds s_ed.wrap_col.
 */
static void auto_wrap_current_line(void)
{
    if (s_ed.wrap_col <= 0) {
        return;
    }

    for (int iter = 0; iter < 16; iter++) {
        char *line = s_ed.lines[s_ed.cur_row];
        size_t len = strlen(line);
        if (strncmp(line, "-----BEGIN PGP ", 15) == 0 ||
            strncmp(line, "-----END PGP ", 13) == 0) {
            break;
        }
        int line_cols = byte_to_display_col(line, len);
        if (line_cols <= s_ed.wrap_col) {
            break;
        }

        size_t limit_byte = display_col_to_byte(line, s_ed.wrap_col);
        if (limit_byte == 0 || limit_byte >= len) {
            break;
        }

        /* Prefer breaking at the last whitespace at or before wrap_col */
        size_t break_pos = 0;
        for (size_t i = limit_byte; i > 0; i--) {
            if (line[i] == ' ' || line[i] == '\t') {
                break_pos = i;
                break;
            }
        }

        if (break_pos > 0) {
            const char *tail = line + break_pos + 1;
            size_t tail_len = len - (break_pos + 1);
            if (!insert_line_at(s_ed.cur_row + 1, tail, tail_len)) {
                break;
            }
            s_ed.lines[s_ed.cur_row][break_pos] = '\0';
            if (s_ed.cur_col_byte > break_pos) {
                s_ed.cur_col_byte -= (break_pos + 1);
                s_ed.cur_row++;
            } else if (s_ed.cur_col_byte == break_pos) {
                s_ed.cur_col_byte = 0;
                s_ed.cur_row++;
            } else {
                break;
            }
        } else {
            /* Single unbroken word longer than wrap_col: hard-wrap at codepoint boundary */
            const char *tail = line + limit_byte;
            size_t tail_len = len - limit_byte;
            if (!insert_line_at(s_ed.cur_row + 1, tail, tail_len)) {
                break;
            }
            s_ed.lines[s_ed.cur_row][limit_byte] = '\0';
            if (s_ed.cur_col_byte > limit_byte) {
                s_ed.cur_col_byte -= limit_byte;
                s_ed.cur_row++;
            } else {
                break;
            }
        }
    }
}

bool gt_editor_handle_key(int ch)
{
    if (!s_ed.is_open) {
        return false;
    }
    ensure_init();

    /* Preserve horizontal display column across vertical Up/Down movement */
    int cur_disp_col = byte_to_display_col(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);

    switch (ch) {
        /* Standalone ESC clears active selection or closes the editor view */
        case 27:
            if (s_ed.has_selection) {
                gt_editor_clear_mark();
                return true;
            }
            if (!gt_editor_confirm_discard("Exit editor with unsaved changes?")) {
                ui_status_set(UI_STATUS_INFO, "Exit editor cancelled (unsaved changes kept).");
                return true;
            }
            gt_editor_close();
            ui_status_set(UI_STATUS_INFO,
                          "Editor hidden (buffer kept in memory). Press Enter or Ctrl+N to reopen.");
            return true;

        /* Mark Setting */
        case 0: /* Ctrl+Space (NUL) */
            gt_editor_set_mark();
            return true;

        /* File, Edit & Crypto Shortcuts */
        case 14: /* Ctrl+N */
            gt_editor_action_new();
            return true;
        case 15: /* Ctrl+O */
            gt_editor_action_open();
            return true;
        case 19: /* Ctrl+S */
            gt_editor_action_save();
            return true;
        case 12: /* Ctrl+L: Toggle .txt / .md format mode */
            gt_editor_toggle_markdown_mode();
            return true;
        case 23: /* Ctrl+W: Configure text wrapping column / toggle wrap */
            gt_editor_action_config_wrap();
            return true;
        case 18: /* Ctrl+R: Encrypt Message */
            gt_crypto_action_encrypt();
            return true;
        case 4:  /* Ctrl+D: Decrypt Message */
            gt_crypto_action_decrypt();
            return true;
        case 2:  /* Ctrl+B: Sign Message */
            gt_crypto_action_sign();
            return true;
        case 24: /* Ctrl+X: Cut selection or current line */
            gt_editor_action_cut();
            return true;
        case 3:  /* Ctrl+C: Copy selection or current line */
            gt_editor_action_copy();
            return true;
        case 22: /* Ctrl+V: Paste clipboard */
        case 21: /* Ctrl+U */
            gt_editor_action_paste();
            return true;
        case 11: /* Ctrl+K: Kill to end of line or kill selection as per Unix standard */
            gt_editor_action_kill_line();
            return true;
        case 25: /* Ctrl+Y: Yank (paste) from kill-buffer as per Unix standard */
            gt_editor_action_yank();
            return true;
        case 26: /* Ctrl+Z: Undo */
            gt_editor_action_undo();
            return true;
        case 28: /* Ctrl+\: Redo */
        case 30: /* Ctrl+^: Redo */
            gt_editor_action_redo();
            return true;

        /* Select All: Ctrl+A */
        case 1: /* Ctrl+A */
            gt_editor_select_all();
            return true;

        /* Beginning / End of Line: Home / End (and Ctrl+E for End) */
        case KEY_HOME:
            if (!s_ed.mark_active) s_ed.has_selection = false;
            s_ed.cur_col_byte = 0;
            return true;

        case KEY_END:
        case 5: /* Ctrl+E */
            if (!s_ed.mark_active) s_ed.has_selection = false;
            s_ed.cur_col_byte = strlen(s_ed.lines[s_ed.cur_row]);
            return true;

        /* Shift + Navigation (Extends Selection Range) */
        case KEY_SLEFT:
            if (!s_ed.has_selection) {
                s_ed.mark_row = s_ed.cur_row;
                s_ed.mark_col_byte = s_ed.cur_col_byte;
                s_ed.has_selection = true;
                s_ed.mark_active = false;
            }
            if (s_ed.cur_col_byte > 0) {
                s_ed.cur_col_byte = utf8_prev_offset(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
            } else if (s_ed.cur_row > 0) {
                s_ed.cur_row--;
                s_ed.cur_col_byte = strlen(s_ed.lines[s_ed.cur_row]);
            }
            return true;

        case KEY_SRIGHT: {
            if (!s_ed.has_selection) {
                s_ed.mark_row = s_ed.cur_row;
                s_ed.mark_col_byte = s_ed.cur_col_byte;
                s_ed.has_selection = true;
                s_ed.mark_active = false;
            }
            size_t len = strlen(s_ed.lines[s_ed.cur_row]);
            if (s_ed.cur_col_byte < len) {
                s_ed.cur_col_byte = utf8_next_offset(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
            } else if (s_ed.cur_row + 1 < s_ed.line_count) {
                s_ed.cur_row++;
                s_ed.cur_col_byte = 0;
            }
            return true;
        }

        case KEY_SUP:
            if (!s_ed.has_selection) {
                s_ed.mark_row = s_ed.cur_row;
                s_ed.mark_col_byte = s_ed.cur_col_byte;
                s_ed.has_selection = true;
                s_ed.mark_active = false;
            }
            if (s_ed.cur_row > 0) {
                s_ed.cur_row--;
                s_ed.cur_col_byte = display_col_to_byte(s_ed.lines[s_ed.cur_row], cur_disp_col);
            }
            return true;

        case KEY_SDOWN:
            if (!s_ed.has_selection) {
                s_ed.mark_row = s_ed.cur_row;
                s_ed.mark_col_byte = s_ed.cur_col_byte;
                s_ed.has_selection = true;
                s_ed.mark_active = false;
            }
            if (s_ed.cur_row + 1 < s_ed.line_count) {
                s_ed.cur_row++;
                s_ed.cur_col_byte = display_col_to_byte(s_ed.lines[s_ed.cur_row], cur_disp_col);
            }
            return true;

        case KEY_SHOME:
            if (!s_ed.has_selection) {
                s_ed.mark_row = s_ed.cur_row;
                s_ed.mark_col_byte = s_ed.cur_col_byte;
                s_ed.has_selection = true;
                s_ed.mark_active = false;
            }
            s_ed.cur_col_byte = 0;
            return true;

        case KEY_SEND:
            if (!s_ed.has_selection) {
                s_ed.mark_row = s_ed.cur_row;
                s_ed.mark_col_byte = s_ed.cur_col_byte;
                s_ed.has_selection = true;
                s_ed.mark_active = false;
            }
            s_ed.cur_col_byte = strlen(s_ed.lines[s_ed.cur_row]);
            return true;

        /* Unshifted Cursor Navigation */
        case KEY_LEFT:
            if (!s_ed.mark_active) s_ed.has_selection = false;
            if (s_ed.cur_col_byte > 0) {
                s_ed.cur_col_byte = utf8_prev_offset(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
            } else if (s_ed.cur_row > 0) {
                s_ed.cur_row--;
                s_ed.cur_col_byte = strlen(s_ed.lines[s_ed.cur_row]);
            }
            return true;

        case KEY_RIGHT: {
            if (!s_ed.mark_active) s_ed.has_selection = false;
            size_t len = strlen(s_ed.lines[s_ed.cur_row]);
            if (s_ed.cur_col_byte < len) {
                s_ed.cur_col_byte = utf8_next_offset(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
            } else if (s_ed.cur_row + 1 < s_ed.line_count) {
                s_ed.cur_row++;
                s_ed.cur_col_byte = 0;
            }
            return true;
        }

        case KEY_UP:
            if (!s_ed.mark_active) s_ed.has_selection = false;
            if (s_ed.cur_row > 0) {
                s_ed.cur_row--;
                s_ed.cur_col_byte = display_col_to_byte(s_ed.lines[s_ed.cur_row], cur_disp_col);
            }
            return true;

        case KEY_DOWN:
            if (!s_ed.mark_active) s_ed.has_selection = false;
            if (s_ed.cur_row + 1 < s_ed.line_count) {
                s_ed.cur_row++;
                s_ed.cur_col_byte = display_col_to_byte(s_ed.lines[s_ed.cur_row], cur_disp_col);
            }
            return true;

        case KEY_PPAGE:
            if (!s_ed.mark_active) s_ed.has_selection = false;
            s_ed.cur_row -= 15;
            if (s_ed.cur_row < 0) s_ed.cur_row = 0;
            s_ed.cur_col_byte = display_col_to_byte(s_ed.lines[s_ed.cur_row], cur_disp_col);
            return true;

        case KEY_NPAGE:
            if (!s_ed.mark_active) s_ed.has_selection = false;
            s_ed.cur_row += 15;
            if (s_ed.cur_row >= s_ed.line_count) s_ed.cur_row = s_ed.line_count - 1;
            s_ed.cur_col_byte = display_col_to_byte(s_ed.lines[s_ed.cur_row], cur_disp_col);
            return true;

        /* Line Splitting & Deletion */
        case '\n':
        case '\r':
        case KEY_ENTER:
            push_undo_snapshot();
            if (s_ed.has_selection) {
                delete_selection();
            }
            split_current_line();
            return true;

        case '\t':
            push_undo_snapshot();
            if (s_ed.has_selection) {
                delete_selection();
            }
            if (insert_bytes_in_line(s_ed.cur_row, s_ed.cur_col_byte, "    ", 4)) {
                s_ed.cur_col_byte += 4;
                s_ed.is_modified = true;
            }
            return true;

        case KEY_BACKSPACE:
        case 127:
        case 8:
            push_undo_snapshot();
            if (s_ed.has_selection) {
                delete_selection();
                return true;
            }
            if (s_ed.cur_col_byte > 0) {
                size_t prev = utf8_prev_offset(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
                erase_bytes_in_line(s_ed.cur_row, prev, s_ed.cur_col_byte - prev);
                s_ed.cur_col_byte = prev;
                s_ed.is_modified = true;
            } else if (s_ed.cur_row > 0) {
                size_t prev_len = strlen(s_ed.lines[s_ed.cur_row - 1]);
                s_ed.cur_row--;
                s_ed.cur_col_byte = prev_len;
                join_with_next_line(s_ed.cur_row);
            }
            return true;

        case KEY_DC: {
            push_undo_snapshot();
            if (s_ed.has_selection) {
                delete_selection();
                return true;
            }
            size_t len = strlen(s_ed.lines[s_ed.cur_row]);
            if (s_ed.cur_col_byte < len) {
                size_t next = utf8_next_offset(s_ed.lines[s_ed.cur_row], s_ed.cur_col_byte);
                erase_bytes_in_line(s_ed.cur_row, s_ed.cur_col_byte, next - s_ed.cur_col_byte);
                s_ed.is_modified = true;
            } else if (s_ed.cur_row + 1 < s_ed.line_count) {
                join_with_next_line(s_ed.cur_row);
            }
            return true;
        }

        default:
            break;
    }

    /* Printable ASCII character (0x20 .. 0x7E) */
    if (ch >= 32 && ch <= 126) {
        push_undo_snapshot();
        if (s_ed.has_selection) {
            delete_selection();
        }
        char c = (char)ch;
        if (insert_bytes_in_line(s_ed.cur_row, s_ed.cur_col_byte, &c, 1)) {
            s_ed.cur_col_byte++;
            s_ed.is_modified = true;
            auto_wrap_current_line();
        }
        return true;
    }

    /* Multi-byte UTF-8 lead byte (0xC2 .. 0xF4) */
    if (ch >= 0xC2 && ch <= 0xF4 && ch < KEY_MIN) {
        push_undo_snapshot();
        if (s_ed.has_selection) {
            delete_selection();
        }
        int expected = 2;
        if ((ch & 0xF0) == 0xE0) expected = 3;
        else if ((ch & 0xF8) == 0xF0) expected = 4;

        char utf8_buf[4];
        int got = 0;
        utf8_buf[got++] = (char)(unsigned char)ch;

        nodelay(stdscr, TRUE);
        while (got < expected) {
            int next_b = getch();
            if (next_b == ERR) break;
            utf8_buf[got++] = (char)(unsigned char)next_b;
        }
        nodelay(stdscr, FALSE);

        if (insert_bytes_in_line(s_ed.cur_row, s_ed.cur_col_byte, utf8_buf, (size_t)got)) {
            s_ed.cur_col_byte += (size_t)got;
            s_ed.is_modified = true;
            auto_wrap_current_line();
        }
        return true;
    }

    return false;
}

bool gt_editor_handle_mouse(const ui_layout_t *layout,
                            int mouse_x, int mouse_y, mmask_t bstate)
{
    if (!s_ed.is_open || !layout) return false;

    ensure_init();
    int text_y, text_x, text_h, text_w, gutter_w;
    get_editor_viewport(layout, &text_y, &text_x, &text_h, &text_w, &gutter_w);
    (void)gutter_w;

    /* 1. Click / Drag inside the editable text viewport moves cursor and marks selection */
    if (mouse_y >= text_y && mouse_y < text_y + text_h &&
        mouse_x >= 1 && mouse_x < layout->cols - 1) {
        int target_row = s_ed.scroll_row + (mouse_y - text_y);
        if (target_row < 0) target_row = 0;
        if (target_row >= s_ed.line_count) target_row = s_ed.line_count - 1;

        int target_col = s_ed.scroll_col + ((mouse_x >= text_x) ? (mouse_x - text_x) : 0);
        size_t target_byte = display_col_to_byte(s_ed.lines[target_row], target_col);

        if (bstate & BUTTON1_DOUBLE_CLICKED) {
            /* Double-click selects word under cursor */
            s_ed.cur_row = target_row;
            const char *l = s_ed.lines[target_row];
            size_t llen = strlen(l);
            if (target_byte > llen) target_byte = llen;
            size_t wstart = target_byte;
            while (wstart > 0 && !isspace((unsigned char)l[wstart - 1])) {
                wstart = utf8_prev_offset(l, wstart);
            }
            size_t wend = target_byte;
            while (wend < llen && !isspace((unsigned char)l[wend])) {
                wend = utf8_next_offset(l, wend);
            }
            s_ed.mark_row = target_row;
            s_ed.mark_col_byte = wstart;
            s_ed.cur_row = target_row;
            s_ed.cur_col_byte = wend;
            s_ed.has_selection = (wstart != wend);
            s_ed.mark_active = false;
            s_ed.mouse_dragging = false;
            return true;
        }

        if (bstate & BUTTON1_PRESSED) {
            s_ed.mark_row = target_row;
            s_ed.mark_col_byte = target_byte;
            s_ed.cur_row = target_row;
            s_ed.cur_col_byte = target_byte;
            s_ed.has_selection = false;
            s_ed.mark_active = false;
            s_ed.mouse_dragging = true;
            return true;
        }

        if (s_ed.mouse_dragging || (bstate & (BUTTON1_CLICKED | BUTTON1_RELEASED))) {
            s_ed.cur_row = target_row;
            s_ed.cur_col_byte = target_byte;
            if (s_ed.cur_row != s_ed.mark_row || s_ed.cur_col_byte != s_ed.mark_col_byte) {
                s_ed.has_selection = true;
            } else if (bstate & BUTTON1_CLICKED) {
                s_ed.has_selection = false;
            }
            if (bstate & (BUTTON1_RELEASED | BUTTON1_CLICKED)) {
                s_ed.mouse_dragging = false;
            }
            return true;
        }

        return true;
    }

    /* 2. Click on the bottom toolbar triggers corresponding action */
    int bar_y = layout->client_top + layout->client_height - 1;
    if (mouse_y == bar_y && (bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED))) {
        /* " [^O]Open [^S]Save [^C]Copy [^X]Cut [^V]Paste [^K]Kill [^Y]Yank [Esc]Close " */
        int rel = mouse_x - 2;
        if (rel >= 1 && rel <= 8) {
            gt_editor_action_open();
        } else if (rel >= 9 && rel <= 16) {
            gt_editor_action_save();
        } else if (rel >= 17 && rel <= 24) {
            gt_editor_action_copy();
        } else if (rel >= 25 && rel <= 31) {
            gt_editor_action_cut();
        } else if (rel >= 32 && rel <= 40) {
            gt_editor_action_paste();
        } else if (rel >= 41 && rel <= 48) {
            gt_editor_action_kill_line();
        } else if (rel >= 49 && rel <= 56) {
            gt_editor_action_yank();
        } else if (rel >= 57 && rel <= 67) {
            if (!gt_editor_confirm_discard("Exit editor with unsaved changes?")) {
                ui_status_set(UI_STATUS_INFO, "Exit editor cancelled (unsaved changes kept).");
                return true;
            }
            gt_editor_close();
            ui_status_set(UI_STATUS_INFO, "Editor hidden (buffer kept in memory).");
        }
        return true;
    }

    return false;
}
