/**
 * @file layout.c
 * @brief Implementation of layout scaling and desktop background rendering.
 *
 * Handles terminal size updates, verifies the 80x24 baseline rule, and renders
 * the classic solid Borland blue desktop workspace.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/layout.h"
#include "ui/colors.h"
#include <curses.h>

void ui_layout_update(ui_layout_t *layout)
{
    if (!layout) {
        return;
    }

    /* Retrieve current terminal width and height from ncurses */
    getmaxyx(stdscr, layout->lines, layout->cols);

    /* Enforce 80x24 baseline rule: features degraded if below threshold */
    layout->is_full_featured = (layout->cols >= UI_BASELINE_COLS &&
                                layout->lines >= UI_BASELINE_LINES);

    /* Layout geometry allocations */
    layout->menu_top      = 0;
    layout->menu_height   = 1;

    layout->status_height = 1;
    layout->status_top    = (layout->lines > 1) ? (layout->lines - 1) : 0;

    layout->client_top    = 1;
    layout->client_bottom = (layout->lines > 2) ? (layout->lines - 2) : 1;
    layout->client_height = (layout->lines > 2) ? (layout->lines - 2) : 0;
    layout->client_width  = layout->cols;
}

void ui_desktop_render(const ui_layout_t *layout)
{
    if (!layout || layout->client_height <= 0) {
        return;
    }

    /* Activate Borland desktop color pair (white on blue) */
    attron(COLOR_PAIR(UI_COLOR_PAIR_DESKTOP));

    /* Fill the client workspace with spaces to establish blue canvas */
    for (int y = layout->client_top; y <= layout->client_bottom; y++) {
        move(y, 0);
        for (int x = 0; x < layout->cols; x++) {
            /* Classic Borland pattern: clean solid space */
            addch(' ');
        }
    }

    attroff(COLOR_PAIR(UI_COLOR_PAIR_DESKTOP));
}
