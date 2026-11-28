/**
 * @file status.c
 * @brief Implementation of the educational GPG command bar and bottom status line.
 *
 * Renders the latest executed GPG command on the row immediately above the
 * status bar (LINES - 2) to teach the user GPG CLI invocations, alongside
 * operation results, keyboard hints, and resolution indicators on (LINES - 1).
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/status.h"
#include "ui/colors.h"
#include "ui/utf8_util.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <curses.h>

/* Internal status message state */
static char s_status_buffer[UI_STATUS_MAX_LEN] = "Ready.";
static ui_status_level_t s_status_level = UI_STATUS_INFO;

/* Internal latest executed GPG command state */
static char s_cmd_buffer[UI_CMD_MAX_LEN] = "(no gpg command run yet - open Keys menu or press Alt+K)";

/* Ring buffer of executed GPG commands for File -> Command Log */
typedef struct {
    char timestamp[16];
    char cmd[UI_CMD_MAX_LEN];
} ui_cmd_hist_entry_t;

static ui_cmd_hist_entry_t s_cmd_hist[UI_CMD_HISTORY_MAX];
static int s_cmd_hist_count = 0;
static int s_cmd_hist_head  = 0; /* Index where next entry will be written */

void ui_status_init(void)
{
    snprintf(s_status_buffer, sizeof(s_status_buffer), "%s", "Ready.");
    s_status_level = UI_STATUS_INFO;
    snprintf(s_cmd_buffer, sizeof(s_cmd_buffer), "%s",
             "(no gpg command run yet - open Keys menu or press Alt+K)");
    s_cmd_hist_count = 0;
    s_cmd_hist_head  = 0;
}

void ui_status_set(ui_status_level_t level, const char *fmt, ...)
{
    if (!fmt) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    vsnprintf(s_status_buffer, sizeof(s_status_buffer), fmt, args);
    va_end(args);

    s_status_level = level;
}

const char *ui_status_get_message(void)
{
    return s_status_buffer;
}

void ui_status_set_command(const char *cmd)
{
    if (!cmd || cmd[0] == '\0') {
        return;
    }

    /* Sanitize any embedded newlines into spaces so the single-line bar stays clean */
    size_t i = 0;
    for (; cmd[i] != '\0' && i + 1 < sizeof(s_cmd_buffer); i++) {
        char c = cmd[i];
        s_cmd_buffer[i] = (c == '\n' || c == '\r') ? ' ' : c;
    }
    s_cmd_buffer[i] = '\0';

    /* Append to command history ring buffer with HH:MM:SS timestamp */
    ui_cmd_hist_entry_t *slot = &s_cmd_hist[s_cmd_hist_head];
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt) {
        strftime(slot->timestamp, sizeof(slot->timestamp), "%H:%M:%S", lt);
    } else {
        snprintf(slot->timestamp, sizeof(slot->timestamp), "--:--:--");
    }
    snprintf(slot->cmd, sizeof(slot->cmd), "%s", s_cmd_buffer);

    s_cmd_hist_head = (s_cmd_hist_head + 1) % UI_CMD_HISTORY_MAX;
    if (s_cmd_hist_count < UI_CMD_HISTORY_MAX) {
        s_cmd_hist_count++;
    }
}

const char *ui_status_get_command(void)
{
    return s_cmd_buffer;
}

int ui_status_get_cmd_history_count(void)
{
    return s_cmd_hist_count;
}

const char *ui_status_get_cmd_history_entry(int index, char *time_out, size_t time_cap)
{
    if (index < 0 || index >= s_cmd_hist_count) {
        return NULL;
    }
    int pos = (s_cmd_hist_head - 1 - index + UI_CMD_HISTORY_MAX * 2) % UI_CMD_HISTORY_MAX;
    if (time_out && time_cap > 0) {
        snprintf(time_out, time_cap, "%s", s_cmd_hist[pos].timestamp);
    }
    return s_cmd_hist[pos].cmd;
}

void ui_status_clear_cmd_history(void)
{
    s_cmd_hist_count = 0;
    s_cmd_hist_head  = 0;
}

/**
 * @brief Render the dedicated educational GPG command line bar above the status line.
 */
static void render_command_bar(const ui_layout_t *layout)
{
    if (!layout->show_cmd_bar || layout->cmd_top < 0) {
        return;
    }

    int y = layout->cmd_top;
    const char *prefix = " GPG $ ";
    int prefix_len = (int)strlen(prefix);

    /* Fill command line bar background */
    attron(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));
    move(y, 0);
    for (int x = 0; x < layout->cols; x++) {
        addch(' ');
    }

    /* Render highlighted prompt prefix */
    if (layout->cols > prefix_len + 2) {
        move(y, 0);
        attron(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR_LBL) | A_BOLD);
        addstr(prefix);
        attroff(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR_LBL) | A_BOLD);

        /* Render latest executed command string using UTF-8 display width */
        attron(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));
        int avail = layout->cols - prefix_len - 1;
        int cmd_cols = gt_utf8_display_width(s_cmd_buffer);

        if (avail > 0) {
            char cmd_disp[UI_CMD_MAX_LEN];
            if (cmd_cols <= avail) {
                gt_utf8_format_col(s_cmd_buffer, avail, false, cmd_disp, sizeof(cmd_disp));
                addstr(cmd_disp);
            } else if (avail > 4) {
                gt_utf8_format_col(s_cmd_buffer, avail - 3, false, cmd_disp, sizeof(cmd_disp));
                addstr(cmd_disp);
                addstr("...");
            } else {
                gt_utf8_format_col(s_cmd_buffer, avail, false, cmd_disp, sizeof(cmd_disp));
                addstr(cmd_disp);
            }
        }
    }

    attroff(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));
}

void ui_status_render(const ui_layout_t *layout)
{
    if (!layout || layout->lines <= 0 || layout->cols <= 0) {
        return;
    }

    /* 1. Render the educational GPG command bar on the line above the status bar */
    render_command_bar(layout);

    /* 2. Render the bottom status line */
    int y = layout->status_top;

    /* Fill background bar with status color pair */
    attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    move(y, 0);
    for (int x = 0; x < layout->cols; x++) {
        addch(' ');
    }

    /* Print operation result message on the left */
    move(y, 1);

    /* Highlight success, errors, or warnings in UEI-tema colors */
    if (s_status_level == UI_STATUS_ERROR) {
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        printw(" [Error] ");
        attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        addch(' ');
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS) | A_BOLD);
    } else if (s_status_level == UI_STATUS_WARN) {
        attron(COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD);
        printw("[Notice] ");
        attroff(COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD);
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    } else if (s_status_level == UI_STATUS_SUCCESS) {
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_OK) | A_BOLD);
        printw("[OK] ");
        attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_OK) | A_BOLD);
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    } else {
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    }

    /* Truncate status message safely by UTF-8 display columns */
    int max_msg_len = layout->cols - (layout->is_full_featured ? 42 : 18);
    if (max_msg_len < 10) {
        max_msg_len = layout->cols - 2;
    }
    if (max_msg_len > 0) {
        char temp[UI_STATUS_MAX_LEN * 2];
        gt_utf8_format_col(s_status_buffer, max_msg_len, false, temp, sizeof(temp));
        addstr(temp);
    }

    /* Right-aligned shortcut hints and resolution indicators */
    if (layout->is_full_featured) {
        /* Full 80x24 resolution: Display function keys and Byobu alternatives */
        const char *hints = "F9:Menu | F10/F12:Quit | F1:Help ";
        int hint_len = (int)strlen(hints);
        int hint_x = layout->cols - hint_len - 1;

        if (hint_x > 0) {
            move(y, hint_x);
            /* F9 (Menu) */
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            addstr(" F9 ");
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
            addstr("Menu ");

            /* F10/F12 (Quit) */
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            addstr(" F10/F12 ");
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
            addstr("Quit ");

            /* F1 (Help) */
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            addstr(" F1 ");
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
            addstr("Help");
        }
    } else {
        /* Below 80x24: Show compact degraded indicator */
        const char *badge = "[<80x24 Compact] ";
        int badge_len = (int)strlen(badge);
        int badge_x = layout->cols - badge_len;
        if (badge_x > 0) {
            move(y, badge_x);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
            addstr(badge);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        }
    }

    attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
}
