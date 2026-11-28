/**
 * @file settings_view.c
 * @brief Implementation of the interactive Settings modal dialog.
 *
 * @author Anders Sikvall
 * @date 2026-11-28
 */

#include "ui/settings_view.h"
#include "config.h"
#include "gpg/gpg_cmd.h"
#include "ui/colors.h"
#include "ui/editor.h"
#include "ui/status.h"
#include "ui/utf8_util.h"

#include <curses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gt_settings_show(int initial_focus)
{
    if (!stdscr) return;

    gt_config_t *cfg = gt_config_get();
    char gpg_path[512];
    char keyserver[256];
    char wrap_buf[16];
    int theme = cfg->theme;
    bool md_default = cfg->markdown_default;
    bool def_armor = cfg->default_armor;

    snprintf(gpg_path, sizeof(gpg_path), "%s", cfg->gpg_path[0] ? cfg->gpg_path : "gpg");
    snprintf(keyserver, sizeof(keyserver), "%s",
             cfg->keyserver[0] ? cfg->keyserver : "hkps://keys.openpgp.org");
    snprintf(wrap_buf, sizeof(wrap_buf), "%d", cfg->wrap_col);

    int orig_theme = (int)ui_colors_get_theme();

    /*
     * Focus stops:
     * 0: GPG Path
     * 1: Keyserver
     * 2: Color Theme
     * 3: Wrap Column
     * 4: Default .md checkbox
     * 5: Default Armor checkbox
     * 6: [ OK ]
     * 7: [ Cancel ]
     */
    int focus = (initial_focus >= 0 && initial_focus <= 5) ? initial_focus : 0;
    bool confirmed = false;

    int win_w = (COLS > 72) ? 70 : (COLS - 2);
    int win_h = 16;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 17;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    char cfg_path[600] = "~/.config/gt/settings";
    gt_config_get_path(cfg_path, sizeof(cfg_path));

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Settings (~/.config/gt/settings) ", true);

        ui_draw_field_label(win_y + 2, colon_x, "GPG Binary");
        ui_draw_text_field(win_y + 2, field_x, field_w, gpg_path, focus == 0, false);

        ui_draw_field_label(win_y + 4, colon_x, "Keyserver");
        ui_draw_text_field(win_y + 4, field_x, field_w, keyserver, focus == 1, false);

        ui_draw_field_label(win_y + 6, colon_x, "Color Theme");
        const char *tname = ui_colors_get_theme_name((ui_theme_id_t)theme);
        ui_draw_selector_field(win_y + 6, field_x, field_w,
                               tname ? tname : "UEI-tema", focus == 2);

        ui_draw_field_label(win_y + 8, colon_x, "Wrap Column");
        ui_draw_text_field(win_y + 8, field_x, field_w, wrap_buf, focus == 3, false);

        ui_draw_field_label(win_y + 10, colon_x, "Default Buffer");
        ui_draw_checkbox(win_y + 10, field_x, field_w,
                         md_default ? "Markdown (.md)" : "Plain Text (.txt)",
                         md_default, focus == 4);

        ui_draw_field_label(win_y + 11, colon_x, "Default Format");
        ui_draw_checkbox(win_y + 11, field_x, field_w,
                         def_armor ? "ASCII Armor (.asc)" : "Binary (.gpg)",
                         def_armor, focus == 5);

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 6) ? 0 : ((focus == 7) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) break;
        if (ch == '\t') { focus = (focus + 1) % 8; continue; }
        if (ch == KEY_BTAB) { focus = (focus + 7) % 8; continue; }

        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 2) focus = 0;
                else if (mev.y == win_y + 4) focus = 1;
                else if (mev.y == win_y + 6) {
                    focus = 2;
                    theme = (theme + 1) % UI_THEME_COUNT;
                    ui_colors_apply_theme((ui_theme_id_t)theme);
                } else if (mev.y == win_y + 8) focus = 3;
                else if (mev.y == win_y + 10) { focus = 4; md_default = !md_default; }
                else if (mev.y == win_y + 11) { focus = 5; def_armor = !def_armor; }
                else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0 || focus == 1 || focus == 3) {
            char *target = (focus == 0) ? gpg_path : ((focus == 1) ? keyserver : wrap_buf);
            size_t cap   = (focus == 0) ? sizeof(gpg_path) : ((focus == 1) ? sizeof(keyserver) : sizeof(wrap_buf));
            size_t len   = strlen(target);
            if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                if (len > 0) target[len - 1] = '\0';
            } else if (ch == KEY_UP) {
                if (focus > 0) focus--;
            } else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus++;
            } else if (focus == 3) {
                if (ch >= '0' && ch <= '9' && len + 1 < cap) {
                    target[len] = (char)ch;
                    target[len + 1] = '\0';
                }
            } else if (ch >= 32 && ch <= 126 && len + 1 < cap) {
                target[len] = (char)ch;
                target[len + 1] = '\0';
            }
        } else if (focus == 2) {
            if (ch == KEY_LEFT) {
                theme = (theme - 1 + UI_THEME_COUNT) % UI_THEME_COUNT;
                ui_colors_apply_theme((ui_theme_id_t)theme);
            } else if (ch == KEY_RIGHT || ch == ' ') {
                theme = (theme + 1) % UI_THEME_COUNT;
                ui_colors_apply_theme((ui_theme_id_t)theme);
            } else if (ch == KEY_UP) {
                focus = 1;
            } else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = 3;
            }
        } else if (focus == 4) {
            if (ch == ' ') md_default = !md_default;
            else if (ch == KEY_UP) focus = 3;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 5;
        } else if (focus == 5) {
            if (ch == ' ') def_armor = !def_armor;
            else if (ch == KEY_UP) focus = 4;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 6;
        } else if (focus == 6) {
            if (ch == KEY_LEFT || ch == KEY_UP) focus = 5;
            else if (ch == KEY_RIGHT) focus = 7;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 7) {
            if (ch == KEY_LEFT) focus = 6;
            else if (ch == KEY_UP) focus = 5;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                break;
            }
        }
    }

    if (!confirmed) {
        ui_colors_apply_theme((ui_theme_id_t)orig_theme);
        ui_status_set(UI_STATUS_INFO, "Settings cancelled.");
        return;
    }

    snprintf(cfg->gpg_path, sizeof(cfg->gpg_path), "%s", gpg_path[0] ? gpg_path : "gpg");
    snprintf(cfg->keyserver, sizeof(cfg->keyserver), "%s",
             keyserver[0] ? keyserver : "hkps://keys.openpgp.org");
    cfg->theme = theme;
    int parsed_wrap = atoi(wrap_buf);
    cfg->wrap_col = (parsed_wrap <= 0) ? 0 : (parsed_wrap < 20 ? 20 : (parsed_wrap > 500 ? 500 : parsed_wrap));
    cfg->markdown_default = md_default;
    cfg->default_armor = def_armor;

    /* Apply settings immediately to active subsystems */
    gt_gpg_set_binary(cfg->gpg_path);
    ui_colors_apply_theme((ui_theme_id_t)cfg->theme);
    gt_editor_set_wrap_col(cfg->wrap_col);
    gt_editor_set_markdown_mode(cfg->markdown_default);

    if (gt_config_save()) {
        ui_status_set(UI_STATUS_SUCCESS, "Settings saved to %s (gpg: %s).",
                      cfg_path, cfg->gpg_path);
    } else {
        ui_status_set(UI_STATUS_WARN, "Settings applied (could not write %s).", cfg_path);
    }
}
