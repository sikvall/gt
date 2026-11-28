/**
 * @file colors.c
 * @brief Implementation of UEI-tema (default), form widgets, and multi-theme engine.
 *
 * Ports the UEI-tema color profile and companion themes from UEI-Logg,
 * taking full advantage of 256-color terminals while degrading cleanly on
 * standard 8/16-color terminals, and provides shared colon-aligned form
 * field and OK/Cancel button renderers.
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
                             short field_act_bg, short field_act_fg,
                             short field_inact_bg, short field_inact_fg,
                             short sel_bg, short sel_fg, short top_bg, short top_fg,
                             short top_accent, short status_ok, short status_warn,
                             short tagged_bg, short cmd_bg, short cmd_fg, short cmd_lbl)
{
    init_pair(UI_COLOR_PAIR_DESKTOP,       fg_text,        bg_main);
    init_pair(UI_COLOR_PAIR_WINDOW,        fg_text,        bg_main);
    init_pair(UI_COLOR_PAIR_MENUBAR,       top_fg,         top_bg);
    init_pair(UI_COLOR_PAIR_MENU_HOTKEY,   top_accent,     top_bg);
    init_pair(UI_COLOR_PAIR_APP_TITLE,     top_accent,     top_bg);
    init_pair(UI_COLOR_PAIR_MENU_SEL,      sel_fg,         sel_bg);
    init_pair(UI_COLOR_PAIR_MENU_SEL_HK,   title,          sel_bg);
    init_pair(UI_COLOR_PAIR_STATUS,        fg_text,        bg_main);
    init_pair(UI_COLOR_PAIR_STATUS_KEY,    top_bg,         border);
    init_pair(UI_COLOR_PAIR_STATUS_WARN,   fg_text,        status_warn);
    init_pair(UI_COLOR_PAIR_STATUS_OK,     status_ok,      bg_main);
    init_pair(UI_COLOR_PAIR_BORDER,        border,         bg_main);
    init_pair(UI_COLOR_PAIR_BORDER_ACTIVE, border_act,     bg_main);
    init_pair(UI_COLOR_PAIR_TITLE,         title,          bg_main);
    init_pair(UI_COLOR_PAIR_LABEL,         label,          bg_main);
    init_pair(UI_COLOR_PAIR_FIELD_ACT,     field_act_fg,   field_act_bg);
    init_pair(UI_COLOR_PAIR_FIELD_INACT,   field_inact_fg, field_inact_bg);
    init_pair(UI_COLOR_PAIR_KEY_TAGGED,    fg_text,        tagged_bg);
    init_pair(UI_COLOR_PAIR_CMDBAR,        cmd_fg,         cmd_bg);
    init_pair(UI_COLOR_PAIR_CMDBAR_LBL,    cmd_lbl,        cmd_bg);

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
             *    field_act:     208 Varm Orange på 237 Mörk skiffergrå
             *    field_inact:   255 Kritvit på 235 Djup kolgrå (visuellt infällt fält)
             *    sel:           208 Orange (Varm) på 24 Havsblå
             *    topbar:        236 Mörkgrå på 250 Ljusgrå (med 196 Klar röd accent)
             */
            bind_theme_slots(
                pick_color(17,  COLOR_BLUE),    /* bg_main: Marinblå */
                pick_color(221, COLOR_YELLOW),  /* fg_text: Solgul */
                pick_color(29,  COLOR_GREEN),   /* border: Skogsgrön */
                pick_color(178, COLOR_YELLOW),  /* border_active: Bärnsten/Guld */
                pick_color(255, COLOR_WHITE),   /* title: Kritvit */
                pick_color(221, COLOR_YELLOW),  /* label: Solgul */
                pick_color(237, COLOR_CYAN),    /* field_act_bg: Fokuserad skiffer */
                pick_color(208, COLOR_BLACK),   /* field_act_fg: Varm Orange */
                pick_color(235, COLOR_BLACK),   /* field_inact_bg: Infälld kolgrå */
                pick_color(255, COLOR_WHITE),   /* field_inact_fg: Kritvit */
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
                COLOR_BLACK, COLOR_WHITE,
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
                pick_color(238, COLOR_BLUE),  pick_color(255, COLOR_WHITE),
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
                pick_color(238, COLOR_BLUE),  pick_color(229, COLOR_WHITE),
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
                pick_color(236, COLOR_BLUE),  pick_color(254, COLOR_WHITE),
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
                pick_color(238, COLOR_BLUE),  pick_color(255, COLOR_WHITE),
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
                pick_color(237, COLOR_BLUE),  pick_color(221, COLOR_WHITE),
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
                pick_color(235, COLOR_BLUE),  pick_color(221, COLOR_YELLOW),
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
    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int r = 0; r < h; r++) {
        mvhline(y + r, x, ' ', w);
    }

    /* Draw frame in active (amber/gold) or standard (forest green) border pair */
    int border_pair = is_active ? UI_COLOR_PAIR_BORDER_ACTIVE : UI_COLOR_PAIR_BORDER;
    attr_t border_attr = is_active ? A_BOLD : A_NORMAL;

    attrset(COLOR_PAIR(border_pair) | border_attr);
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

    /* Render crisp chalk-white header title */
    if (title && title[0] != '\0') {
        int tcols = gt_utf8_display_width(title);
        if (tcols + 4 <= w) {
            int tx = x + (w - tcols) / 2;
            attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
            mvaddstr(y, tx, title);
        }
    }
    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
}

void ui_draw_field_label(int y, int colon_x, const char *keyword)
{
    if (!keyword) return;
    int kw_cols = gt_utf8_display_width(keyword);
    int start_x = colon_x - kw_cols;
    if (start_x < 1) start_x = 1;

    attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
    mvaddstr(y, start_x, keyword);
    mvaddch(y, colon_x, ':');
}

void ui_draw_text_field(int y, int field_x, int field_w,
                        const char *value, bool focused, bool masked)
{
    if (field_w < 3) return;
    attr_t attr = focused
                  ? (COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT) | A_BOLD)
                  : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT);
    attrset(attr);
    mvhline(y, field_x, ' ', field_w);

    const char *txt = value ? value : "";
    int inner_w = field_w - 2; /* 1-space left inset + 1-cell cursor room */
    if (inner_w < 1) inner_w = 1;

    if (masked) {
        size_t plen = strlen(txt);
        int stars = (int)plen;
        int max_stars = focused ? (inner_w - 1) : inner_w;
        if (max_stars < 0) max_stars = 0;
        if (stars > max_stars) stars = max_stars;

        move(y, field_x + 1);
        for (int i = 0; i < stars; i++) {
            addch('*');
        }
        if (focused && stars < inner_w) {
            addch('_');
        }
    } else {
        /* Left-justify text inside visual field; scroll tail into view if long */
        int max_txt_w = focused ? (inner_w - 1) : inner_w;
        if (max_txt_w < 1) max_txt_w = 1;

        const char *view_ptr = txt;
        while (*view_ptr != '\0' && gt_utf8_display_width(view_ptr) > max_txt_w) {
            view_ptr++;
            while (((unsigned char)*view_ptr & 0xC0) == 0x80) {
                view_ptr++;
            }
        }

        char fitted[512];
        int drawn = gt_utf8_format_col(view_ptr, max_txt_w, false, fitted, sizeof(fitted));
        mvaddstr(y, field_x + 1, fitted);
        if (focused && drawn < inner_w) {
            mvaddch(y, field_x + 1 + drawn, '_');
        }
    }
}

void ui_draw_selector_field(int y, int field_x, int field_w,
                            const char *value, bool focused)
{
    if (field_w < 4) return;
    attr_t attr = focused
                  ? (COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT) | A_BOLD)
                  : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT);
    attrset(attr);
    mvhline(y, field_x, ' ', field_w);

    char wrapped[256];
    snprintf(wrapped, sizeof(wrapped), "< %s >", value ? value : "");

    char fitted[256];
    gt_utf8_format_col(wrapped, field_w - 2, false, fitted, sizeof(fitted));
    mvaddstr(y, field_x + 1, fitted);
}

void ui_draw_checkbox(int y, int x, int w, const char *label,
                      bool checked, bool focused)
{
    if (w < 5) return;
    attr_t attr = focused
                  ? (COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT) | A_BOLD)
                  : (checked
                     ? (COLOR_PAIR(UI_COLOR_PAIR_KEY_TAGGED) | A_BOLD)
                     : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT));
    attrset(attr);
    mvhline(y, x, ' ', w);

    char buf[160];
    snprintf(buf, sizeof(buf), "[%c] %s", checked ? 'x' : ' ', label ? label : "");
    char fitted[160];
    gt_utf8_format_col(buf, w - 2, false, fitted, sizeof(fitted));
    mvaddstr(y, x + 1, fitted);
}

void ui_draw_ok_cancel_buttons(int y, int win_x, int win_w,
                               const char *ok_label, const char *cancel_label,
                               int active_btn, int *out_ok_x, int *out_cancel_x)
{
    const char *ok_txt = (ok_label && ok_label[0]) ? ok_label : "[    OK    ]";
    const char *ca_txt = (cancel_label && cancel_label[0]) ? cancel_label : "[  Cancel  ]";

    int ok_w = gt_utf8_display_width(ok_txt);
    int ca_w = gt_utf8_display_width(ca_txt);
    int gap  = 6;
    int total_w = ok_w + gap + ca_w;

    int ok_x = win_x + (win_w - total_w) / 2;
    int ca_x = ok_x + ok_w + gap;

    if (out_ok_x) *out_ok_x = ok_x;
    if (out_cancel_x) *out_cancel_x = ca_x;

    attrset(active_btn == 0
            ? (COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD)
            : (COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD));
    mvaddstr(y, ok_x, ok_txt);

    attrset(active_btn == 1
            ? (COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD)
            : COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
    mvaddstr(y, ca_x, ca_txt);
}

void ui_colors_show_selector(void)
{
    int term_lines = 0, term_cols = 0;
    getmaxyx(stdscr, term_lines, term_cols);

    int win_w = (term_cols > 68) ? 66 : (term_cols - 2);
    int win_h = UI_THEME_COUNT + 7;
    if (win_w < 30 || term_lines < win_h + 2) {
        return;
    }

    int win_x = (term_cols - win_w) / 2;
    int win_y = (term_lines - win_h) / 2;

    ui_theme_id_t orig_theme = s_current_theme;
    int sel = (int)s_current_theme;
    int focus = 0; /* 0 = Theme List, 1 = OK, 2 = Cancel */
    bool open = true;

    curs_set(0);
    while (open) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w,
                           " Color Theme Preferences (Live Preview) ", true);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL));
        mvaddstr(win_y + 1, win_x + 2,
                 "Up/Down: Preview | Tab/Shift+Tab: Buttons | Enter: OK | Esc: Cancel");

        for (int i = 0; i < UI_THEME_COUNT; i++) {
            const char *tname = ui_colors_get_theme_name((ui_theme_id_t)i);
            char row_buf[128];
            snprintf(row_buf, sizeof(row_buf), " %d. %s", i + 1, tname ? tname : "");

            char padded[160];
            gt_utf8_format_col(row_buf, win_w - 6, true, padded, sizeof(padded));

            attr_t pair = (i == sel)
                          ? ((focus == 0 ? COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL)
                                         : COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT)) | A_BOLD)
                          : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT);
            attrset(pair);
            mvaddstr(win_y + 3 + i, win_x + 3, padded);
        }

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 1) ? 0 : ((focus == 2) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) {
            ui_colors_apply_theme(orig_theme);
            open = false;
        } else if (ch == '\t') {
            focus = (focus + 1) % 3;
        } else if (ch == KEY_BTAB) {
            focus = (focus + 2) % 3;
        } else if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                int idx = mev.y - (win_y + 3);
                if (mev.x >= win_x + 3 && mev.x < win_x + win_w - 3 &&
                    idx >= 0 && idx < UI_THEME_COUNT) {
                    focus = 0;
                    sel = idx;
                    ui_colors_apply_theme((ui_theme_id_t)sel);
                    if (mev.bstate & BUTTON1_DOUBLE_CLICKED) {
                        open = false;
                    }
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) {
                        ui_colors_apply_theme((ui_theme_id_t)sel);
                        open = false;
                    } else if (mev.x >= ca_x && mev.x < ca_x + 12) {
                        ui_colors_apply_theme(orig_theme);
                        open = false;
                    }
                }
            }
        } else if (focus == 0) {
            if (ch == KEY_UP || ch == 'k') {
                sel = (sel - 1 + UI_THEME_COUNT) % UI_THEME_COUNT;
                ui_colors_apply_theme((ui_theme_id_t)sel);
            } else if (ch == KEY_DOWN || ch == 'j') {
                sel = (sel + 1) % UI_THEME_COUNT;
                ui_colors_apply_theme((ui_theme_id_t)sel);
            } else if (ch >= '1' && ch < '1' + UI_THEME_COUNT) {
                sel = ch - '1';
                ui_colors_apply_theme((ui_theme_id_t)sel);
                open = false;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                ui_colors_apply_theme((ui_theme_id_t)sel);
                open = false;
            }
        } else if (focus == 1) {
            if (ch == KEY_RIGHT) focus = 2;
            else if (ch == KEY_UP) focus = 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                ui_colors_apply_theme((ui_theme_id_t)sel);
                open = false;
            }
        } else if (focus == 2) {
            if (ch == KEY_LEFT) focus = 1;
            else if (ch == KEY_UP) focus = 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                ui_colors_apply_theme(orig_theme);
                open = false;
            }
        }
    }
}

/**
 * @brief Helper to wrap multi-line UTF-8 text into fixed-width display rows.
 */
static int wrap_multiline_text(const char *text, int max_cols,
                               char out_lines[][160], int max_lines)
{
    if (!text || text[0] == '\0' || max_cols < 8 || max_lines <= 0) {
        return 0;
    }

    int count = 0;
    const char *p = text;

    while (*p != '\0' && count < max_lines) {
        /* Skip leading CR */
        if (*p == '\r') {
            p++;
            continue;
        }
        if (*p == '\n') {
            out_lines[count][0] = '\0';
            count++;
            p++;
            continue;
        }

        /* Find end of current logical line */
        const char *nl = strchr(p, '\n');
        size_t seg_len = nl ? (size_t)(nl - p) : strlen(p);
        while (seg_len > 0 && p[seg_len - 1] == '\r') {
            seg_len--;
        }

        /* Emit wrapped chunks of at most max_cols display columns */
        size_t consumed = 0;
        while (consumed < seg_len && count < max_lines) {
            /* Copy remaining logical line slice into temp buffer for UTF-8 column fitting */
            size_t rem = seg_len - consumed;
            char slice[512];
            if (rem >= sizeof(slice)) rem = sizeof(slice) - 1;
            memcpy(slice, p + consumed, rem);
            slice[rem] = '\0';

            gt_utf8_format_col(slice, max_cols, false, out_lines[count], 160);
            size_t chunk_bytes = strlen(out_lines[count]);
            if (chunk_bytes == 0) {
                break;
            }

            /* Prefer breaking at last space if line wrapped mid-sentence */
            if (consumed + chunk_bytes < seg_len && chunk_bytes > 16) {
                char *last_sp = strrchr(out_lines[count], ' ');
                if (last_sp && (size_t)(last_sp - out_lines[count]) > chunk_bytes / 2) {
                    *last_sp = '\0';
                    chunk_bytes = (size_t)(last_sp - out_lines[count]) + 1; /* skip space */
                }
            }

            consumed += chunk_bytes;
            count++;
        }

        p = nl ? (nl + 1) : (p + seg_len);
    }

    return count;
}

void ui_show_result_modal(const char *title, bool is_good,
                          const char *headline, const char *detail,
                          const char *cmd_str)
{
    int term_lines = 0, term_cols = 0;
    getmaxyx(stdscr, term_lines, term_cols);

    int win_w = (term_cols > 78) ? 76 : (term_cols - 2);
    int win_h = (term_lines > 21) ? 19 : (term_lines - 2);
    if (win_w < 26 || win_h < 10) {
        return;
    }

    int win_x = (term_cols - win_w) / 2;
    int win_y = (term_lines - win_h) / 2;
    int inner_w = win_w - 6;

    char wrapped_detail[64][160];
    int detail_count = wrap_multiline_text(
        (detail && detail[0] != '\0') ? detail : "(No additional diagnostic output)",
        inner_w - 2, wrapped_detail, 64);

    char wrapped_cmd[16][160];
    int cmd_count = (cmd_str && cmd_str[0] != '\0')
                    ? wrap_multiline_text(cmd_str, inner_w - 2, wrapped_cmd, 16)
                    : 0;

    int cmd_box_rows = (cmd_count > 0) ? ((cmd_count > 3) ? 3 : cmd_count) : 0;
    int cmd_section_h = (cmd_box_rows > 0) ? (cmd_box_rows + 2) : 0;
    int detail_box_h = win_h - 6 - cmd_section_h;
    if (detail_box_h < 3) detail_box_h = 3;

    int scroll = 0;
    int max_scroll = (detail_count > detail_box_h) ? (detail_count - detail_box_h) : 0;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, title, true);

        /* 1. Headline banner */
        attr_t banner_attr = is_good
                             ? (COLOR_PAIR(UI_COLOR_PAIR_STATUS_OK) | A_BOLD)
                             : (COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        attrset(banner_attr);
        char head_fit[160];
        gt_utf8_format_col(headline ? headline : "", inner_w, false, head_fit, sizeof(head_fit));
        mvaddstr(win_y + 1, win_x + 3, head_fit);

        /* 2. Multi-line scrollable detail / GPG stderr viewport */
        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
        if (max_scroll > 0) {
            mvprintw(win_y + 2, win_x + 3,
                     "GPG Output / Details (Up/Down to scroll %d-%d of %d):",
                     scroll + 1, scroll + detail_box_h, detail_count);
        } else {
            mvaddstr(win_y + 2, win_x + 3, "GPG Output / Details:");
        }

        int d_top = win_y + 3;
        for (int r = 0; r < detail_box_h; r++) {
            int idx = scroll + r;
            attrset(COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT));
            mvhline(d_top + r, win_x + 3, ' ', inner_w);
            if (idx < detail_count) {
                mvaddstr(d_top + r, win_x + 4, wrapped_detail[idx]);
            }
        }

        /* 3. Wrapped Executed GPG CLI box */
        if (cmd_box_rows > 0) {
            int c_lbl_y = d_top + detail_box_h + 1;
            attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
            mvaddstr(c_lbl_y, win_x + 3, "Executed GPG CLI:");
            for (int r = 0; r < cmd_box_rows; r++) {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));
                mvhline(c_lbl_y + 1 + r, win_x + 3, ' ', inner_w);
                if (r < cmd_count) {
                    mvaddstr(c_lbl_y + 1 + r, win_x + 4, wrapped_cmd[r]);
                }
            }
        }

        /* 4. Bottom [ OK ] button */
        const char *btn = "[    OK    ]";
        int btn_y = win_y + win_h - 2;
        int bx = win_x + (win_w - (int)strlen(btn)) / 2;
        attrset(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
        mvaddstr(btn_y, bx, btn);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == KEY_UP || ch == 'k') {
            if (scroll > 0) scroll--;
        } else if (ch == KEY_DOWN || ch == 'j') {
            if (scroll < max_scroll) scroll++;
        } else if (ch == KEY_PPAGE) {
            scroll -= detail_box_h;
            if (scroll < 0) scroll = 0;
        } else if (ch == KEY_NPAGE) {
            scroll += detail_box_h;
            if (scroll > max_scroll) scroll = max_scroll;
        } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER ||
                   ch == 27 || ch == ' ' || ch == 'q') {
            break;
        } else if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == btn_y) {
                    break;
                }
            }
        }
    }
}
