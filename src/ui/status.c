/**
 * @file status.c
 * @brief Implementation of the bottom status line.
 *
 * Formats and renders operation results, status banners, keyboard reminders,
 * and resolution status indicators according to screen scaling rules.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/status.h"
#include "ui/colors.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <curses.h>

/* Internal status state */
static char s_status_buffer[UI_STATUS_MAX_LEN] = "Ready.";
static ui_status_level_t s_status_level = UI_STATUS_INFO;

void ui_status_init(void)
{
    snprintf(s_status_buffer, sizeof(s_status_buffer), "%s", "Ready.");
    s_status_level = UI_STATUS_INFO;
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

void ui_status_render(const ui_layout_t *layout)
{
    if (!layout || layout->lines <= 0 || layout->cols <= 0) {
        return;
    }

    int y = layout->status_top;

    /* Fill background bar with status color pair */
    attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    move(y, 0);
    for (int x = 0; x < layout->cols; x++) {
        addch(' ');
    }

    /* Print operation result message on the left */
    move(y, 1);

    /* Highlight errors or warnings if applicable */
    if (s_status_level == UI_STATUS_ERROR) {
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        printw("[Error] ");
        attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS) | A_BOLD);
    } else if (s_status_level == UI_STATUS_WARN) {
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
        printw("[Notice] ");
        attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    } else {
        attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
    }

    /* Truncate status message if line length is small */
    int max_msg_len = layout->cols - (layout->is_full_featured ? 42 : 16);
    if (max_msg_len < 10) {
        max_msg_len = layout->cols - 2;
    }
    if (max_msg_len > 0) {
        char temp[UI_STATUS_MAX_LEN];
        snprintf(temp, sizeof(temp), "%.*s", max_msg_len, s_status_buffer);
        printw("%s", temp);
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
            addstr("F9");
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
            addstr(":Menu | ");

            /* F10/F12 (Quit) */
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            addstr("F10/F12");
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
            addstr(":Quit | ");

            /* F1 (Help) */
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            addstr("F1");
            attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS));
            addstr(":Help ");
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
