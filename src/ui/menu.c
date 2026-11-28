/**
 * @file menu.c
 * @brief Implementation of top menu bar, Borland dropdowns, hotkeys, and mouse clicks.
 *
 * Provides menu registration, unique first-letter verification, F9/Ctrl+T
 * activation, Alt+letter shortcut decoding, mouse click hit-testing on top-bar
 * menus and dropdown choices, and UTF-8 column-accurate Borland rendering.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/menu.h"
#include "ui/colors.h"
#include "ui/utf8_util.h"
#include "version.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <curses.h>

/* Global menu bar singleton */
static ui_menu_bar_t s_menu_bar;

/**
 * @brief Helper to register a new menu item.
 */
static void menu_add_item(ui_menu_t *menu, const char *label, char hotkey,
                          const char *shortcut, ui_menu_action_t action)
{
    if (!menu || menu->item_count >= UI_MENU_MAX_ITEMS) {
        return;
    }

    ui_menu_item_t *item = &menu->items[menu->item_count++];
    item->label = label;
    item->hotkey_char = hotkey;
    item->shortcut = shortcut;
    item->action_id = action;
    item->is_separator = false;
    item->is_enabled = true;

    /* Expand dropdown width using UTF-8 display width rather than byte length */
    int lbl_cols = gt_utf8_display_width(label);
    int sc_cols  = shortcut ? (gt_utf8_display_width(shortcut) + 4) : 0;
    int needed_width = lbl_cols + sc_cols + 4;
    if (needed_width > menu->width) {
        menu->width = needed_width;
    }
}

/**
 * @brief Helper to register a horizontal divider in a dropdown menu.
 */
static void menu_add_separator(ui_menu_t *menu)
{
    if (!menu || menu->item_count >= UI_MENU_MAX_ITEMS) {
        return;
    }

    ui_menu_item_t *item = &menu->items[menu->item_count++];
    item->label = "";
    item->hotkey_char = '\0';
    item->shortcut = NULL;
    item->action_id = MENU_ACTION_NONE;
    item->is_separator = true;
    item->is_enabled = false;
}

void ui_menu_init(void)
{
    memset(&s_menu_bar, 0, sizeof(s_menu_bar));
    s_menu_bar.is_active = false;
    s_menu_bar.active_menu_idx = 0;
    s_menu_bar.active_item_idx = 0;

    /*
     * Build standard menu hierarchy.
     * Rule: No two menus may share the same first letter!
     * 1. File     ('F')
     * 2. Message  ('M')  — Placed to the right of File
     * 3. Keys     ('K')
     * 4. Settings ('S')
     * 5. Help     ('H')
     */

    /* --- 1. File Menu ('F') --- */
    ui_menu_t *file_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    file_menu->title = "File";
    file_menu->first_letter = 'F';
    file_menu->width = 30;
    menu_add_item(file_menu, "New Message",             'N', "Ctrl+N",  MENU_ACTION_FILE_NEW);
    menu_add_item(file_menu, "Open File...",            'O', "Ctrl+O",  MENU_ACTION_FILE_OPEN);
    menu_add_item(file_menu, "Save Message",            'S', "Ctrl+S",  MENU_ACTION_FILE_SAVE);
    menu_add_separator(file_menu);
    menu_add_item(file_menu, "Encrypt File...",         'E', NULL,      MENU_ACTION_FILE_ENCRYPT);
    menu_add_item(file_menu, "Decrypt File...",         'D', NULL,      MENU_ACTION_FILE_DECRYPT);
    menu_add_item(file_menu, "Sign File...",            'i', NULL,      MENU_ACTION_FILE_SIGN);
    menu_add_item(file_menu, "Verify File Signature...", 'V', NULL,     MENU_ACTION_FILE_VERIFY);
    menu_add_separator(file_menu);
    menu_add_item(file_menu, "Command Log",             'L', NULL,      MENU_ACTION_FILE_COMMAND_LOG);
    menu_add_separator(file_menu);
    menu_add_item(file_menu, "Exit",                    'x', "F10/F12", MENU_ACTION_FILE_EXIT);

    /* --- 2. Message Menu ('M') --- */
    ui_menu_t *msg_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    msg_menu->title = "Message";
    msg_menu->first_letter = 'M';
    msg_menu->width = 28;
    menu_add_item(msg_menu, "Encrypt Message", 'E', "Ctrl+R", MENU_ACTION_MSG_ENCRYPT);
    menu_add_item(msg_menu, "Decrypt Message", 'D', "Ctrl+D", MENU_ACTION_MSG_DECRYPT);
    menu_add_separator(msg_menu);
    menu_add_item(msg_menu, "Sign Message",    'S', "Ctrl+B", MENU_ACTION_MSG_SIGN);
    menu_add_item(msg_menu, "Verify Sign",     'V', "Ctrl+Y", MENU_ACTION_MSG_VERIFY);

    /* --- 3. Keys Menu ('K') --- */
    ui_menu_t *keys_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    keys_menu->title = "Keys";
    keys_menu->first_letter = 'K';
    keys_menu->width = 30;
    menu_add_item(keys_menu, "List Public Keys",          'P', NULL, MENU_ACTION_KEYS_LIST_PUB);
    menu_add_item(keys_menu, "List Secret Keys",          'S', NULL, MENU_ACTION_KEYS_LIST_SEC);
    menu_add_separator(keys_menu);
    menu_add_item(keys_menu, "Search Keys...",            'e', NULL, MENU_ACTION_KEYS_SEARCH);
    menu_add_item(keys_menu, "Import Key...",             'I', NULL, MENU_ACTION_KEYS_IMPORT);
    menu_add_item(keys_menu, "Export Selected...",        'E', NULL, MENU_ACTION_KEYS_EXPORT);
    menu_add_item(keys_menu, "Export Secret Key...",      'B', NULL, MENU_ACTION_KEYS_EXPORT_SEC);
    menu_add_item(keys_menu, "Export Revocation Cert...", 'R', NULL, MENU_ACTION_KEYS_REVOKE);
    menu_add_item(keys_menu, "Update Key Info...",        'U', NULL, MENU_ACTION_KEYS_UPDATE);
    menu_add_item(keys_menu, "Delete Selected...",        'D', NULL, MENU_ACTION_KEYS_DELETE);
    menu_add_separator(keys_menu);
    menu_add_item(keys_menu, "Generate Keypair",          'G', NULL, MENU_ACTION_KEYS_GENERATE);

    /* --- 4. Settings Menu ('S') --- */
    ui_menu_t *settings_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    settings_menu->title = "Settings";
    settings_menu->first_letter = 'S';
    settings_menu->width = 26;
    menu_add_item(settings_menu, "GPG Executable Path", 'G', NULL, MENU_ACTION_SETTINGS_GPG_PATH);
    menu_add_item(settings_menu, "Keyserver Config",    'K', NULL, MENU_ACTION_SETTINGS_KEYSERVER);
    menu_add_item(settings_menu, "Display Options",     'D', NULL, MENU_ACTION_SETTINGS_DISPLAY);
    menu_add_item(settings_menu, "Color Preferences",   'C', NULL, MENU_ACTION_SETTINGS_COLORS);

    /* --- 5. Help Menu ('H') --- */
    ui_menu_t *help_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    help_menu->title = "Help";
    help_menu->first_letter = 'H';
    help_menu->width = 30;
    menu_add_item(help_menu, "Keyboard Shortcuts", 'K', "F1/Ctrl+G", MENU_ACTION_HELP_SHORTCUTS);
    menu_add_item(help_menu, "Key Management",     'M', NULL,        MENU_ACTION_HELP_KEY_MGMT);
    menu_add_item(help_menu, "Editor & Crypto",    'E', NULL,        MENU_ACTION_HELP_EDITOR_CRYPTO);
    menu_add_item(help_menu, "GPG CLI Guide",      'G', NULL,        MENU_ACTION_HELP_CLI_GUIDE);
    menu_add_separator(help_menu);
    menu_add_item(help_menu, "About gt",           'A', NULL,        MENU_ACTION_HELP_ABOUT);

    /* Pre-compute default coordinates for 80-column baseline */
    ui_menu_compute_positions(UI_BASELINE_COLS);
}

bool ui_menu_is_active(void)
{
    return s_menu_bar.is_active;
}

int ui_menu_get_active_index(void)
{
    return s_menu_bar.active_menu_idx;
}

void ui_menu_activate(int menu_index)
{
    s_menu_bar.is_active = true;
    if (menu_index >= 0 && menu_index < s_menu_bar.menu_count) {
        s_menu_bar.active_menu_idx = menu_index;
    } else {
        s_menu_bar.active_menu_idx = 0;
    }
    s_menu_bar.active_item_idx = 0;
}

void ui_menu_deactivate(void)
{
    s_menu_bar.is_active = false;
    s_menu_bar.active_item_idx = 0;
}

void ui_menu_compute_positions(int term_cols)
{
    char title_buf[64];
    snprintf(title_buf, sizeof(title_buf), " %s %s ", GT_PROJECT_NAME, GT_VERSION_STRING);
    int cur_x = gt_utf8_display_width(title_buf) + 2;

    for (int i = 0; i < s_menu_bar.menu_count; i++) {
        ui_menu_t *menu = &s_menu_bar.menus[i];
        int title_cols = gt_utf8_display_width(menu->title);

        menu->x_pos     = cur_x;
        menu->bar_width = title_cols + 2; /* ' ' + title + ' ' */

        int dx = cur_x;
        if (term_cols > 0 && dx + menu->width > term_cols - 1) {
            dx = term_cols - menu->width - 1;
            if (dx < 0) dx = 0;
        }
        menu->drop_x = dx;

        cur_x += menu->bar_width + 1; /* +1 separator space between menu titles */
    }
}

/**
 * @brief Search top menus for one matching the given first letter.
 */
static int find_menu_by_letter(char ch)
{
    char upper = (char)toupper((unsigned char)ch);
    for (int i = 0; i < s_menu_bar.menu_count; i++) {
        if (s_menu_bar.menus[i].first_letter == upper) {
            return i;
        }
    }
    return -1;
}

ui_menu_action_t ui_menu_handle_mouse(int mouse_x, int mouse_y,
                                      mmask_t bstate, bool *out_consumed)
{
    if (out_consumed) {
        *out_consumed = false;
    }

    /*
     * React on left-button click, press, or double-click, ignoring standalone
     * BUTTON1_RELEASED so press-and-release never double-triggers a menu item.
     */
    const mmask_t click_mask = BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED;
    if (!(bstate & click_mask)) {
        return MENU_ACTION_NONE;
    }

    /* 1. Click on the Top Menu Bar (row 0) */
    if (mouse_y == 0) {
        for (int i = 0; i < s_menu_bar.menu_count; i++) {
            const ui_menu_t *menu = &s_menu_bar.menus[i];
            if (mouse_x >= menu->x_pos && mouse_x < menu->x_pos + menu->bar_width) {
                if (out_consumed) *out_consumed = true;
                if (s_menu_bar.is_active && s_menu_bar.active_menu_idx == i) {
                    /* Clicking the already-open menu header closes it */
                    ui_menu_deactivate();
                } else {
                    ui_menu_activate(i);
                }
                return MENU_ACTION_NONE;
            }
        }

        /* Clicked on non-menu portion of row 0: close open dropdown if active */
        if (s_menu_bar.is_active) {
            ui_menu_deactivate();
            if (out_consumed) *out_consumed = true;
        }
        return MENU_ACTION_NONE;
    }

    /* 2. Click while a Dropdown Menu is open */
    if (s_menu_bar.is_active &&
        s_menu_bar.active_menu_idx >= 0 &&
        s_menu_bar.active_menu_idx < s_menu_bar.menu_count) {

        ui_menu_t *active = &s_menu_bar.menus[s_menu_bar.active_menu_idx];
        int drop_left   = active->drop_x;
        int drop_right  = active->drop_x + active->width;
        int drop_top    = 1;
        int drop_bottom = 2 + active->item_count;

        if (mouse_x >= drop_left && mouse_x < drop_right &&
            mouse_y >= drop_top  && mouse_y <= drop_bottom) {
            if (out_consumed) *out_consumed = true;

            int item_idx = mouse_y - 2;
            if (item_idx >= 0 && item_idx < active->item_count) {
                ui_menu_item_t *item = &active->items[item_idx];
                if (item->is_enabled && !item->is_separator) {
                    s_menu_bar.active_item_idx = item_idx;
                    ui_menu_action_t act = item->action_id;
                    ui_menu_deactivate();
                    return act;
                }
            }
            /* Clicked on dropdown border or separator: keep dropdown open */
            return MENU_ACTION_NONE;
        }

        /* Clicked outside the open dropdown: dismiss menu cleanly */
        ui_menu_deactivate();
        if (out_consumed) *out_consumed = true;
        return MENU_ACTION_NONE;
    }

    return MENU_ACTION_NONE;
}

ui_menu_action_t ui_menu_handle_key(int ch)
{
    /* 1. Handle Escape / Alt Sequences */
    if (ch == 27) {
        /* Check if followed quickly by another key (Alt+Key) */
        nodelay(stdscr, TRUE);
        int next_ch = getch();
        nodelay(stdscr, FALSE);

        if (next_ch != ERR) {
            /* Special check for Alt+X (Exit Application in Borland style) */
            if (next_ch == 'x' || next_ch == 'X') {
                return MENU_ACTION_FILE_EXIT;
            }

            /* Match Alt+First Letter of any menu */
            int matched_idx = find_menu_by_letter((char)next_ch);
            if (matched_idx >= 0) {
                ui_menu_activate(matched_idx);
                return MENU_ACTION_NONE;
            }
        } else {
            /* Standalone ESC key: dismiss active menu */
            if (s_menu_bar.is_active) {
                ui_menu_deactivate();
                return MENU_ACTION_NONE;
            }
        }
    }

    /* 2. Global Hotkeys */
    /* F10 or F12: Quit application (also Ctrl+Q) */
    if (ch == KEY_F(10) || ch == KEY_F(12) || ch == 17) {
        if (s_menu_bar.is_active) {
            ui_menu_deactivate();
        }
        return MENU_ACTION_FILE_EXIT;
    }

    /* F11: Strictly RESERVED for window manager fullscreen toggles - NEVER use */
    if (ch == KEY_F(11)) {
        return MENU_ACTION_NONE;
    }

    /* F9 or Ctrl+T (ASCII 20): Toggle menu bar activation */
    if (ch == KEY_F(9) || ch == 20) {
        if (s_menu_bar.is_active) {
            ui_menu_deactivate();
        } else {
            ui_menu_activate(0);
        }
        return MENU_ACTION_NONE;
    }

    /* F1 or Ctrl+G (ASCII 7): Help shortcuts reference */
    if (ch == KEY_F(1) || ch == 7) {
        if (s_menu_bar.is_active) {
            ui_menu_deactivate();
        }
        return MENU_ACTION_HELP_SHORTCUTS;
    }

    /* 3. If menu is NOT active, ignore other navigation keys */
    if (!s_menu_bar.is_active) {
        return MENU_ACTION_NONE;
    }

    /* 4. Navigation while menu is active */
    ui_menu_t *cur_menu = &s_menu_bar.menus[s_menu_bar.active_menu_idx];

    switch (ch) {
        case KEY_LEFT:
            s_menu_bar.active_menu_idx = (s_menu_bar.active_menu_idx - 1 + s_menu_bar.menu_count) % s_menu_bar.menu_count;
            s_menu_bar.active_item_idx = 0;
            return MENU_ACTION_NONE;

        case KEY_RIGHT:
            s_menu_bar.active_menu_idx = (s_menu_bar.active_menu_idx + 1) % s_menu_bar.menu_count;
            s_menu_bar.active_item_idx = 0;
            return MENU_ACTION_NONE;

        case KEY_UP:
            if (cur_menu->item_count > 0) {
                do {
                    s_menu_bar.active_item_idx = (s_menu_bar.active_item_idx - 1 + cur_menu->item_count) % cur_menu->item_count;
                } while (cur_menu->items[s_menu_bar.active_item_idx].is_separator);
            }
            return MENU_ACTION_NONE;

        case KEY_DOWN:
            if (cur_menu->item_count > 0) {
                do {
                    s_menu_bar.active_item_idx = (s_menu_bar.active_item_idx + 1) % cur_menu->item_count;
                } while (cur_menu->items[s_menu_bar.active_item_idx].is_separator);
            }
            return MENU_ACTION_NONE;

        case '\n':
        case KEY_ENTER: {
            if (s_menu_bar.active_item_idx >= 0 &&
                s_menu_bar.active_item_idx < cur_menu->item_count) {
                ui_menu_item_t *sel = &cur_menu->items[s_menu_bar.active_item_idx];
                if (sel->is_enabled && !sel->is_separator) {
                    ui_menu_action_t act = sel->action_id;
                    ui_menu_deactivate();
                    return act;
                }
            }
            return MENU_ACTION_NONE;
        }

        default:
            for (int i = 0; i < cur_menu->item_count; i++) {
                ui_menu_item_t *item = &cur_menu->items[i];
                if (item->is_enabled && !item->is_separator &&
                    tolower((unsigned char)item->hotkey_char) == tolower((unsigned char)ch)) {
                    ui_menu_action_t act = item->action_id;
                    ui_menu_deactivate();
                    return act;
                }
            }
            break;
    }

    return MENU_ACTION_NONE;
}

void ui_menu_render(const ui_layout_t *layout)
{
    if (!layout || layout->cols <= 0) {
        return;
    }

    /* Update menu coordinates for current terminal width */
    ui_menu_compute_positions(layout->cols);

    /* 1. Paint top row background */
    attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
    move(0, 0);
    for (int x = 0; x < layout->cols; x++) {
        addch(' ');
    }

    /* 2. Render Application Title & Version */
    char title_buf[64];
    snprintf(title_buf, sizeof(title_buf), " %s %s ", GT_PROJECT_NAME, GT_VERSION_STRING);

    attron(COLOR_PAIR(UI_COLOR_PAIR_APP_TITLE) | A_BOLD);
    mvaddstr(0, 0, title_buf);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_APP_TITLE) | A_BOLD);

    /* Divider vertical pipe */
    attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
    addch('|');
    addch(' ');

    /* 3. Render Menu Titles with Highlighted First Letters */
    for (int i = 0; i < s_menu_bar.menu_count; i++) {
        ui_menu_t *menu = &s_menu_bar.menus[i];
        bool is_selected = (s_menu_bar.is_active && s_menu_bar.active_menu_idx == i);

        move(0, menu->x_pos);
        if (is_selected) {
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
            addch(' ');
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD);
            addch(menu->title[0]);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
            addstr(&menu->title[1]);
            addch(' ');
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
        } else {
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
            addch(' ');
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
            addch(menu->title[0]);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
            addstr(&menu->title[1]);
            addch(' ');
        }
    }
    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));

    /* 4. If Menu Bar is active, render the open dropdown window */
    if (s_menu_bar.is_active &&
        s_menu_bar.active_menu_idx >= 0 &&
        s_menu_bar.active_menu_idx < s_menu_bar.menu_count) {

        ui_menu_t *active = &s_menu_bar.menus[s_menu_bar.active_menu_idx];
        int start_x = active->drop_x;
        int width   = active->width;

        /* Draw top border */
        attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
        move(1, start_x);
        addch(ACS_ULCORNER);
        for (int i = 0; i < width - 2; i++) {
            addch(ACS_HLINE);
        }
        addch(ACS_URCORNER);

        /* Draw items */
        for (int i = 0; i < active->item_count; i++) {
            ui_menu_item_t *item = &active->items[i];
            int y = 2 + i;
            move(y, start_x);

            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
            addch(ACS_VLINE);

            if (item->is_separator) {
                addch(ACS_LTEE);
                for (int w = 0; w < width - 4; w++) {
                    addch(ACS_HLINE);
                }
                addch(ACS_RTEE);
            } else {
                bool item_sel = (s_menu_bar.active_item_idx == i);
                int text_width = width - 4;

                if (item_sel) {
                    attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
                } else {
                    attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
                }

                addch(' ');

                const char *lbl = item->label;
                int lbl_cols = gt_utf8_display_width(lbl);
                int sc_cols  = item->shortcut ? gt_utf8_display_width(item->shortcut) : 0;

                /* Find first matching ASCII hotkey occurrence and render intact UTF-8 slices */
                const char *hk_ptr = NULL;
                if (item->hotkey_char != '\0') {
                    for (const char *p = lbl; *p != '\0'; p++) {
                        if ((unsigned char)*p < 0x80 &&
                            tolower((unsigned char)*p) == tolower((unsigned char)item->hotkey_char)) {
                            hk_ptr = p;
                            break;
                        }
                    }
                }

                if (hk_ptr) {
                    if (hk_ptr > lbl) {
                        addnstr(lbl, (int)(hk_ptr - lbl));
                    }
                    if (item_sel) {
                        attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD);
                        addch((unsigned char)*hk_ptr);
                        attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD);
                        attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
                    } else {
                        attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
                        addch((unsigned char)*hk_ptr);
                        attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
                        attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
                    }
                    if (*(hk_ptr + 1) != '\0') {
                        addstr(hk_ptr + 1);
                    }
                } else {
                    addstr(lbl);
                }

                int pad = text_width - lbl_cols - sc_cols;
                for (int p = 0; p < pad; p++) {
                    addch(' ');
                }

                if (item->shortcut) {
                    addstr(item->shortcut);
                }

                addch(' ');

                if (item_sel) {
                    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
                } else {
                    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
                }
            }

            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
            addch(ACS_VLINE);
        }

        /* Draw bottom border */
        move(2 + active->item_count, start_x);
        addch(ACS_LLCORNER);
        for (int i = 0; i < width - 2; i++) {
            addch(ACS_HLINE);
        }
        addch(ACS_LRCORNER);
        attroff(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
    }
}
