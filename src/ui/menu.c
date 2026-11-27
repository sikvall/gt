/**
 * @file menu.c
 * @brief Implementation of top menu bar, Borland dropdowns, and hotkey navigation.
 *
 * Provides menu registration, unique first-letter verification, F10 activation,
 * Alt+letter shortcut decoding, and Borland Turbo Vision style rendering.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/menu.h"
#include "ui/colors.h"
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

    /* Expand dropdown width if label + shortcut requires more room */
    int needed_width = (int)strlen(label) + (shortcut ? (int)strlen(shortcut) + 4 : 0) + 4;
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
     * 2. Edit     ('E')
     * 3. Keys     ('K')
     * 4. Crypto   ('C')
     * 5. Settings ('S')
     * 6. Help     ('H')
     */

    /* --- 1. File Menu ('F') --- */
    ui_menu_t *file_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    file_menu->title = "File";
    file_menu->first_letter = 'F';
    file_menu->width = 24;
    menu_add_item(file_menu, "New Message",   'N', "Ctrl+N", MENU_ACTION_FILE_NEW);
    menu_add_item(file_menu, "Open File...",  'O', "Ctrl+O", MENU_ACTION_FILE_OPEN);
    menu_add_item(file_menu, "Save Message",  'S', "Ctrl+S", MENU_ACTION_FILE_SAVE);
    menu_add_separator(file_menu);
    menu_add_item(file_menu, "Command Log",   'L', NULL,     MENU_ACTION_FILE_COMMAND_LOG);
    menu_add_separator(file_menu);
    menu_add_item(file_menu, "Exit",          'x', "F10/F12", MENU_ACTION_FILE_EXIT);

    /* --- 2. Edit Menu ('E') --- */
    ui_menu_t *edit_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    edit_menu->title = "Edit";
    edit_menu->first_letter = 'E';
    edit_menu->width = 20;
    menu_add_item(edit_menu, "Cut",           't', "Ctrl+X", MENU_ACTION_EDIT_CUT);
    menu_add_item(edit_menu, "Copy",          'C', "Ctrl+C", MENU_ACTION_EDIT_COPY);
    menu_add_item(edit_menu, "Paste",         'P', "Ctrl+V", MENU_ACTION_EDIT_PASTE);
    menu_add_separator(edit_menu);
    menu_add_item(edit_menu, "Clear Buffer",  'l', NULL,     MENU_ACTION_EDIT_CLEAR);

    /* --- 3. Keys Menu ('K') --- */
    ui_menu_t *keys_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    keys_menu->title = "Keys";
    keys_menu->first_letter = 'K';
    keys_menu->width = 24;
    menu_add_item(keys_menu, "List Public Keys", 'P', NULL,  MENU_ACTION_KEYS_LIST_PUB);
    menu_add_item(keys_menu, "List Secret Keys", 'S', NULL,  MENU_ACTION_KEYS_LIST_SEC);
    menu_add_separator(keys_menu);
    menu_add_item(keys_menu, "Search Keys...",   'e', NULL,  MENU_ACTION_KEYS_SEARCH);
    menu_add_item(keys_menu, "Import Key...",    'I', NULL,  MENU_ACTION_KEYS_IMPORT);
    menu_add_item(keys_menu, "Export Key...",    'E', NULL,  MENU_ACTION_KEYS_EXPORT);
    menu_add_separator(keys_menu);
    menu_add_item(keys_menu, "Generate Keypair", 'G', NULL,  MENU_ACTION_KEYS_GENERATE);

    /* --- 4. Crypto Menu ('C') --- */
    ui_menu_t *crypto_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    crypto_menu->title = "Crypto";
    crypto_menu->first_letter = 'C';
    crypto_menu->width = 24;
    menu_add_item(crypto_menu, "Encrypt Message", 'E', NULL, MENU_ACTION_CRYPTO_ENCRYPT);
    menu_add_item(crypto_menu, "Decrypt Message", 'D', NULL, MENU_ACTION_CRYPTO_DECRYPT);
    menu_add_separator(crypto_menu);
    menu_add_item(crypto_menu, "Sign Message",    'S', NULL, MENU_ACTION_CRYPTO_SIGN);
    menu_add_item(crypto_menu, "Verify Sign",     'V', NULL, MENU_ACTION_CRYPTO_VERIFY);

    /* --- 5. Settings Menu ('S') --- */
    ui_menu_t *settings_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    settings_menu->title = "Settings";
    settings_menu->first_letter = 'S';
    settings_menu->width = 26;
    menu_add_item(settings_menu, "GPG Executable Path", 'G', NULL, MENU_ACTION_SETTINGS_GPG_PATH);
    menu_add_item(settings_menu, "Keyserver Config",    'K', NULL, MENU_ACTION_SETTINGS_KEYSERVER);
    menu_add_item(settings_menu, "Display Options",     'D', NULL, MENU_ACTION_SETTINGS_DISPLAY);
    menu_add_item(settings_menu, "Color Preferences",   'C', NULL, MENU_ACTION_SETTINGS_COLORS);

    /* --- 6. Help Menu ('H') --- */
    ui_menu_t *help_menu = &s_menu_bar.menus[s_menu_bar.menu_count++];
    help_menu->title = "Help";
    help_menu->first_letter = 'H';
    help_menu->width = 30;
    menu_add_item(help_menu, "Keyboard Shortcuts", 'K', "F1/Ctrl+G", MENU_ACTION_HELP_SHORTCUTS);
    menu_add_item(help_menu, "Key Management",     'M', NULL,        MENU_ACTION_HELP_KEY_MGMT);
    menu_add_item(help_menu, "GPG CLI Guide",      'G', NULL,        MENU_ACTION_HELP_CLI_GUIDE);
    menu_add_separator(help_menu);
    menu_add_item(help_menu, "About gt",           'A', NULL,        MENU_ACTION_HELP_ABOUT);
}

bool ui_menu_is_active(void)
{
    return s_menu_bar.is_active;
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
            /* Wrap to previous menu on top bar */
            s_menu_bar.active_menu_idx = (s_menu_bar.active_menu_idx - 1 + s_menu_bar.menu_count) % s_menu_bar.menu_count;
            s_menu_bar.active_item_idx = 0;
            return MENU_ACTION_NONE;

        case KEY_RIGHT:
            /* Wrap to next menu on top bar */
            s_menu_bar.active_menu_idx = (s_menu_bar.active_menu_idx + 1) % s_menu_bar.menu_count;
            s_menu_bar.active_item_idx = 0;
            return MENU_ACTION_NONE;

        case KEY_UP:
            /* Move up, skipping separators */
            if (cur_menu->item_count > 0) {
                do {
                    s_menu_bar.active_item_idx = (s_menu_bar.active_item_idx - 1 + cur_menu->item_count) % cur_menu->item_count;
                } while (cur_menu->items[s_menu_bar.active_item_idx].is_separator);
            }
            return MENU_ACTION_NONE;

        case KEY_DOWN:
            /* Move down, skipping separators */
            if (cur_menu->item_count > 0) {
                do {
                    s_menu_bar.active_item_idx = (s_menu_bar.active_item_idx + 1) % cur_menu->item_count;
                } while (cur_menu->items[s_menu_bar.active_item_idx].is_separator);
            }
            return MENU_ACTION_NONE;

        case '\n':
        case KEY_ENTER: {
            /* Execute currently highlighted item */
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
            /* Check item hotkeys within the current dropdown */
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
    int cur_x = (int)strlen(title_buf) + 2;

    for (int i = 0; i < s_menu_bar.menu_count; i++) {
        ui_menu_t *menu = &s_menu_bar.menus[i];
        menu->x_pos = cur_x;

        bool is_selected = (s_menu_bar.is_active && s_menu_bar.active_menu_idx == i);

        move(0, cur_x);
        if (is_selected) {
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
            addch(' ');
            /* Highlight first letter */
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
            /* Highlight first letter with hotkey color */
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
            addch(menu->title[0]);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
            addstr(&menu->title[1]);
            addch(' ');
        }

        cur_x += (int)strlen(menu->title) + 3;
    }
    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));

    /* 4. If Menu Bar is active, render the open dropdown window */
    if (s_menu_bar.is_active &&
        s_menu_bar.active_menu_idx >= 0 &&
        s_menu_bar.active_menu_idx < s_menu_bar.menu_count) {

        ui_menu_t *active = &s_menu_bar.menus[s_menu_bar.active_menu_idx];
        int start_x = active->x_pos;
        int width   = active->width;

        /* Keep dropdown on screen */
        if (start_x + width > layout->cols - 1) {
            start_x = layout->cols - width - 1;
            if (start_x < 0) start_x = 0;
        }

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

            /* Left border */
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
            addch(ACS_VLINE);

            if (item->is_separator) {
                /* Separator line */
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

                /* Render label with highlighted hotkey */
                const char *lbl = item->label;
                int lbl_len = (int)strlen(lbl);
                bool hotkey_printed = false;

                for (int c = 0; c < lbl_len; c++) {
                    if (!hotkey_printed &&
                        tolower((unsigned char)lbl[c]) == tolower((unsigned char)item->hotkey_char)) {
                        if (item_sel) {
                            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD);
                            addch(lbl[c]);
                            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD);
                            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
                        } else {
                            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
                            addch(lbl[c]);
                            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_HOTKEY) | A_BOLD);
                            attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR));
                        }
                        hotkey_printed = true;
                    } else {
                        addch(lbl[c]);
                    }
                }

                /* Space between label and shortcut */
                int pad = text_width - lbl_len - (item->shortcut ? (int)strlen(item->shortcut) : 0);
                for (int p = 0; p < pad; p++) {
                    addch(' ');
                }

                /* Print shortcut if present */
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

            /* Right border */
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
