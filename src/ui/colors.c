/**
 * @file colors.c
 * @brief Implementation of UEI-tema (default) and multi-theme color schemes.
 *
 * Ports the UEI-tema color profile and companion themes from UEI-Logg,
 * taking full advantage of 256-color terminals while degrading cleanly on
 * standard 8/16-color terminals.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/colors.h"
#include "ui/utf8_util.h"
#include <stdio.h>
#include <string.h>

static ui_theme_id_t s_current_theme = UI_THEME_UEI;
static bool s_colors_ready = false;

static const char *const s_theme_names[UI_THEME_COUNT] = {
    "UEI-tema (Navy / Sun-Yellow / Forest Green / Amber)",
    "Turbo Pascal (Classic Borland Blue & Cyan)",
    "Arktisk Natt (Nord Frost Slate & Ice Cyan)",
    "Field Day (Vintage Radio / Warm Amber)",
    "Solarized Dark (Deep Ocean & Cyan)",
    "Dracula (Neon Twilight Violet & Pink)",
    "Milit\xC3\xA4rradio (Tactical Olive, Khaki & Brass)",
    "Ambra (Retro Monochrome Orange CRT)"
};

/**
 * @brief Select 256-color index when supported, otherwise 8-color ANSI fallback.
 */
static short pick_color(short c256, short c8)
{
    return (COLORS >= 256) ? c256 : c8;
}

const char *ui_colors_get_theme_name(ui_theme_id_t theme)
{
    if (theme < 0 || theme >= UI_THEME_COUNT) {
        return NULL;
    }
    return s_theme_names[theme];
}

ui_theme_id_t ui_colors_get_theme(void)
{
    return s_current_theme;
}

/**
 * @brief Helper to bind all semantic color pairs from a unified theme descriptor.
 */
static void bind_theme_slots(short bg_main, short fg_text, short border,
                             short border_act, short title, short label,
                             short field_bg, short field_fg, short sel_bg,
                             short sel_fg, short top_bg, short top_fg,
                             short top_accent, short status_ok, short status_warn,
                             short tagged_bg, short cmd_bg, short cmd_fg, short cmd_lbl)
{
    init_pair(UI_COLOR_PAIR_DESKTOP,       fg_text,     bg_main);
    init_pair(UI_COLOR_PAIR_WINDOW,        fg_text,     bg_main);
    init_pair(UI_COLOR_PAIR_MENUBAR,       top_fg,      top_bg);
    init_pair(UI_COLOR_PAIR_MENU_HOTKEY,   top_accent,  top_bg);
    init_pair(UI_COLOR_PAIR_APP_TITLE,     top_accent,  top_bg);
    init_pair(UI_COLOR_PAIR_MENU_SEL,      sel_fg,      sel_bg);
    init_pair(UI_COLOR_PAIR_MENU_SEL_HK,   title,       sel_bg);
    init_pair(UI_COLOR_PAIR_STATUS,        fg_text,     bg_main);
    init_pair(UI_COLOR_PAIR_STATUS_KEY,    top_bg,      border);
    init_pair(UI_COLOR_PAIR_STATUS_WARN,   fg_text,     status_warn);
    init_pair(UI_COLOR_PAIR_STATUS_OK,     status_ok,   bg_main);
    init_pair(UI_COLOR_PAIR_BORDER,        border,      bg_main);
    init_pair(UI_COLOR_PAIR_BORDER_ACTIVE, border_act,  bg_main);
    init_pair(UI_COLOR_PAIR_TITLE,         title,       bg_main);
    init_pair(UI_COLOR_PAIR_LABEL,         label,       bg_main);
    init_pair(UI_COLOR_PAIR_FIELD_ACT,     field_fg,    field_bg);
    init_pair(UI_COLOR_PAIR_KEY_TAGGED,    fg_text,     tagged_bg);
    init_pair(UI_COLOR_PAIR_CMDBAR,        cmd_fg,      cmd_bg);
    init_pair(UI_COLOR_PAIR_CMDBAR_LBL,    cmd_lbl,     cmd_bg);

    bkgd(COLOR_PAIR(UI_COLOR_PAIR_DESKTOP));
}

void ui_colors_apply_theme(ui_theme_id_t theme)
{
    if (theme < 0 || theme >= UI_THEME_COUNT) {
        theme = UI_THEME_UEI;
    }
    s_current_theme = theme;

    if (!s_colors_ready || !has_colors()) {
        return;
    }

    switch (theme) {
        case UI_THEME_UEI:
        default: {
            /*
             * 1. UEI-tema (Default — ported directly from sikvall/UEI-Logg):
             *    bg_main:       17  Marinblå (Mörk)
             *    fg_text/label: 221 Solgul (Klar)
             *    border:        29  Skogsgrön
             *    border_active: 178 Bärnsten / Guld
             *    title:         255 Kritvit
             *    field_act:     208 Orange (Varm) på 236 Mörkgrå
             *    sel:           208 Orange (Varm) på 24 Havsblå
             *    topbar:        236 Mörkgrå på 250 Ljusgrå (med 196 Klar röd accent)
             *    status_ok:     84/29 Grön, status_warn: 196 Klar röd
             *    marked:        221 Solgul på 141/54 Violett
             */
            bind_theme_slots(
                pick_color(17,  COLOR_BLUE),    /* bg_main: Marinblå */
                pick_color(221, COLOR_YELLOW),  /* fg_text: Solgul */
                pick_color(29,  COLOR_GREEN),   /* border: Skogsgrön */
                pick_color(178, COLOR_YELLOW),  /* border_active: Bärnsten/Guld */
                pick_color(255, COLOR_WHITE),   /* title: Kritvit */
                pick_color(221, COLOR_YELLOW),  /* label: Solgul */
                pick_color(236, COLOR_BLACK),   /* field_act_bg: Mörkgrå */
                pick_color(208, COLOR_YELLOW),  /* field_act_fg: Varm Orange */
                pick_color(24,  COLOR_CYAN),    /* sel_bg: Havsblå */
                pick_color(208, COLOR_BLACK),   /* sel_fg: Varm Orange */
                pick_color(250, COLOR_WHITE),   /* topbar_bg: Ljusgrå */
                pick_color(236, COLOR_BLACK),   /* topbar_fg: Mörkgrå */
                pick_color(196, COLOR_RED),     /* topbar_accent: Klar röd */
                pick_color(84,  COLOR_GREEN),   /* status_ok: Fosforgrön */
                pick_color(196, COLOR_RED),     /* status_warn: Klar röd */
                pick_color(54,  COLOR_MAGENTA), /* tagged_bg: Djup violett */
                pick_color(234, COLOR_BLACK),   /* cmd_bg: Mörk terminalbas */
                pick_color(255, COLOR_WHITE),   /* cmd_fg: Kritvit */
                pick_color(178, COLOR_YELLOW)   /* cmd_lbl: Bärnsten/Guld */
            );
            break;
        }

        case UI_THEME_TURBO_PASCAL:
            bind_theme_slots(
                COLOR_BLUE, COLOR_YELLOW, COLOR_CYAN, COLOR_WHITE,
                COLOR_WHITE, COLOR_CYAN, COLOR_CYAN, COLOR_BLACK,
                COLOR_CYAN, COLOR_BLACK, COLOR_WHITE, COLOR_BLACK,
                COLOR_RED, COLOR_GREEN, COLOR_RED, COLOR_MAGENTA,
                COLOR_BLACK, COLOR_WHITE, COLOR_YELLOW
            );
            break;

        case UI_THEME_NORD_FROST:
            bind_theme_slots(
                pick_color(236, COLOR_BLACK), pick_color(254, COLOR_WHITE),
                pick_color(67,  COLOR_CYAN),  pick_color(117, COLOR_CYAN),
                pick_color(117, COLOR_CYAN),  pick_color(153, COLOR_CYAN),
                pick_color(117, COLOR_CYAN),  pick_color(236, COLOR_BLACK),
                pick_color(111, COLOR_CYAN),  pick_color(236, COLOR_BLACK),
                pick_color(117, COLOR_CYAN),  pick_color(236, COLOR_BLACK),
                pick_color(203, COLOR_RED),   pick_color(150, COLOR_GREEN),
                pick_color(203, COLOR_RED),   pick_color(139, COLOR_MAGENTA),
                pick_color(234, COLOR_BLACK), pick_color(153, COLOR_WHITE),
                pick_color(222, COLOR_YELLOW)
            );
            break;

        case UI_THEME_FIELD_DAY:
            bind_theme_slots(
                pick_color(235, COLOR_BLACK), pick_color(229, COLOR_WHITE),
                pick_color(137, COLOR_YELLOW),pick_color(214, COLOR_YELLOW),
                pick_color(214, COLOR_YELLOW),pick_color(137, COLOR_YELLOW),
                pick_color(214, COLOR_YELLOW),pick_color(235, COLOR_BLACK),
                pick_color(214, COLOR_YELLOW),pick_color(235, COLOR_BLACK),
                pick_color(214, COLOR_YELLOW),pick_color(235, COLOR_BLACK),
                pick_color(167, COLOR_RED),   pick_color(107, COLOR_GREEN),
                pick_color(167, COLOR_RED),   pick_color(175, COLOR_MAGENTA),
                pick_color(233, COLOR_BLACK), pick_color(229, COLOR_WHITE),
                pick_color(214, COLOR_YELLOW)
            );
            break;

        case UI_THEME_SOLARIZED:
            bind_theme_slots(
                pick_color(234, COLOR_BLACK), pick_color(250, COLOR_WHITE),
                pick_color(241, COLOR_CYAN),  pick_color(37,  COLOR_CYAN),
                pick_color(37,  COLOR_CYAN),  pick_color(33,  COLOR_BLUE),
                pick_color(37,  COLOR_CYAN),  pick_color(234, COLOR_BLACK),
                pick_color(24,  COLOR_BLUE),  pick_color(254, COLOR_WHITE),
                pick_color(37,  COLOR_CYAN),  pick_color(234, COLOR_BLACK),
                pick_color(160, COLOR_RED),   pick_color(106, COLOR_GREEN),
                pick_color(160, COLOR_RED),   pick_color(134, COLOR_MAGENTA),
                pick_color(232, COLOR_BLACK), pick_color(254, COLOR_WHITE),
                pick_color(178, COLOR_YELLOW)
            );
            break;

        case UI_THEME_DRACULA:
            bind_theme_slots(
                pick_color(236, COLOR_BLACK), pick_color(255, COLOR_WHITE),
                pick_color(61,  COLOR_BLUE),  pick_color(141, COLOR_MAGENTA),
                pick_color(117, COLOR_CYAN),  pick_color(212, COLOR_MAGENTA),
                pick_color(117, COLOR_CYAN),  pick_color(236, COLOR_BLACK),
                pick_color(60,  COLOR_MAGENTA),pick_color(255, COLOR_WHITE),
                pick_color(141, COLOR_MAGENTA),pick_color(236, COLOR_BLACK),
                pick_color(228, COLOR_YELLOW),pick_color(84,  COLOR_GREEN),
                pick_color(203, COLOR_RED),   pick_color(212, COLOR_MAGENTA),
                pick_color(234, COLOR_BLACK), pick_color(255, COLOR_WHITE),
                pick_color(84,  COLOR_GREEN)
            );
            break;

        case UI_THEME_MILITARY:
            bind_theme_slots(
                pick_color(234, COLOR_BLACK), pick_color(187, COLOR_WHITE),
                pick_color(65,  COLOR_GREEN), pick_color(178, COLOR_YELLOW),
                pick_color(178, COLOR_YELLOW),pick_color(107, COLOR_GREEN),
                pick_color(178, COLOR_YELLOW),pick_color(234, COLOR_BLACK),
                pick_color(58,  COLOR_GREEN), pick_color(221, COLOR_YELLOW),
                pick_color(178, COLOR_YELLOW),pick_color(234, COLOR_BLACK),
                pick_color(167, COLOR_RED),   pick_color(107, COLOR_GREEN),
                pick_color(167, COLOR_RED),   pick_color(172, COLOR_YELLOW),
                pick_color(232, COLOR_BLACK), pick_color(187, COLOR_WHITE),
                pick_color(221, COLOR_YELLOW)
            );
            break;

        case UI_THEME_AMBER_CRT:
            bind_theme_slots(
                COLOR_BLACK,                  pick_color(208, COLOR_YELLOW),
                pick_color(166, COLOR_YELLOW),pick_color(208, COLOR_YELLOW),
                pick_color(208, COLOR_YELLOW),pick_color(208, COLOR_YELLOW),
                pick_color(208, COLOR_YELLOW),COLOR_BLACK,
                pick_color(208, COLOR_YELLOW),COLOR_BLACK,
                pick_color(208, COLOR_YELLOW),COLOR_BLACK,
                pick_color(130, COLOR_RED),   pick_color(208, COLOR_YELLOW),
                pick_color(196, COLOR_RED),   pick_color(166, COLOR_YELLOW),
                COLOR_BLACK,                  pick_color(208, COLOR_YELLOW),
                pick_color(221, COLOR_YELLOW)
            );
            break;
    }
}

bool ui_colors_init(void)
{
    if (!has_colors()) {
        s_colors_ready = false;
        return false;
    }

    start_color();
    use_default_colors();
    s_colors_ready = true;

    /* Activate signature UEI-tema by default */
    ui_colors_apply_theme(UI_THEME_UEI);
    return true;
}

void ui_draw_framed_box(int y, int x, int h, int w, const char *title, bool is_active)
{
    if (h < 2 || w < 4) {
        return;
    }

    /* Paint interior surface */
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int r = 0; r < h; r++) {
        mvhline(y + r, x, ' ', w);
    }
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    /* Draw frame in active (amber/gold) or standard (forest green) border pair */
    int border_pair = is_active ? UI_COLOR_PAIR_BORDER_ACTIVE : UI_COLOR_PAIR_BORDER;
    int border_attr = is_active ? A_BOLD : 0;

    attron(COLOR_PAIR(border_pair) | border_attr);
    mvaddch(y, x, ACS_ULCORNER);
    mvhline(y, x + 1, ACS_HLINE, w - 2);
    mvaddch(y, x + w - 1, ACS_URCORNER);

    for (int r = 1; r < h - 1; r++) {
        mvaddch(y + r, x, ACS_VLINE);
        mvaddch(y + r, x + w - 1, ACS_VLINE);
    }

    mvaddch(y + h - 1, x, ACS_LLCORNER);
    mvhline(y + h - 1, x + 1, ACS_HLINE, w - 2);
    mvaddch(y + h - 1, x + w - 1, ACS_LRCORNER);
    attroff(COLOR_PAIR(border_pair) | border_attr);

    /* Render crisp chalk-white header title */
    if (title && title[0] != '\0') {
        int tcols = gt_utf8_display_width(title);
        if (tcols + 4 <= w) {
            int tx = x + (w - tcols) / 2;
            attron(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
            mvaddstr(y, tx, title);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
        }
    }
}

void ui_colors_show_selector(void)
{
    int term_lines = 0, term_cols = 0;
    getmaxyx(stdscr, term_lines, term_cols);

    int win_w = (term_cols > 66) ? 64 : (term_cols - 2);
    int win_h = UI_THEME_COUNT + 6;
    if (win_w < 28 || term_lines < win_h + 2) {
        return;
    }

    int win_x = (term_cols - win_w) / 2;
    int win_y = (term_lines - win_h) / 2;

    ui_theme_id_t orig_theme = s_current_theme;
    int sel = (int)s_current_theme;
    bool open = true;

    while (open) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Color Theme Preferences (Live Preview) ", true);

        attron(COLOR_PAIR(UI_COLOR_PAIR_LABEL));
        mvaddstr(win_y + 1, win_x + 2, "Use Up/Down (or click) to preview, Enter to apply, Esc to revert:");
        attroff(COLOR_PAIR(UI_COLOR_PAIR_LABEL));

        for (int i = 0; i < UI_THEME_COUNT; i++) {
            const char *tname = ui_colors_get_theme_name((ui_theme_id_t)i);
            char row_buf[128];
            snprintf(row_buf, sizeof(row_buf), " %d. %s", i + 1, tname ? tname : "");

            char padded[160];
            gt_utf8_format_col(row_buf, win_w - 4, true, padded, sizeof(padded));

            int pair = (i == sel) ? (COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD)
                                  : COLOR_PAIR(UI_COLOR_PAIR_WINDOW);
            attron(pair);
            mvaddstr(win_y + 3 + i, win_x + 2, padded);
            attroff(pair);
        }

        refresh();
        int ch = getch();

        if (ch == 27) {
            ui_colors_apply_theme(orig_theme);
            open = false;
        } else if (ch == '\n' || ch == KEY_ENTER) {
            ui_colors_apply_theme((ui_theme_id_t)sel);
            open = false;
        } else if (ch == KEY_UP || ch == 'k') {
            sel = (sel - 1 + UI_THEME_COUNT) % UI_THEME_COUNT;
            ui_colors_apply_theme((ui_theme_id_t)sel);
        } else if (ch == KEY_DOWN || ch == 'j') {
            sel = (sel + 1) % UI_THEME_COUNT;
            ui_colors_apply_theme((ui_theme_id_t)sel);
        } else if (ch >= '1' && ch < '1' + UI_THEME_COUNT) {
            sel = ch - '1';
            ui_colors_apply_theme((ui_theme_id_t)sel);
            open = false;
        } else if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                int idx = mev.y - (win_y + 3);
                if (mev.x >= win_x + 2 && mev.x < win_x + win_w - 2 &&
                    idx >= 0 && idx < UI_THEME_COUNT) {
                    sel = idx;
                    ui_colors_apply_theme((ui_theme_id_t)sel);
                    if (mev.bstate & BUTTON1_DOUBLE_CLICKED) {
                        open = false;
                    }
                }
            }
        }
    }
}
