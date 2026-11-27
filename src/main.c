/**
 * @file main.c
 * @brief Entry point, CLI flag handler, and main event loop for gt.
 *
 * Sets up the UTF-8 environment, handles standard --help/--version CLI flags,
 * initializes ncursesw with the Borland Turbo Vision color palette, hooks GPG
 * command execution into the educational command bar above the status line,
 * and routes keyboard events across menus, views, and help modals.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "version.h"
#include "i18n.h"
#include "gpg/gpg_runner.h"
#include "ui/colors.h"
#include "ui/layout.h"
#include "ui/status.h"
#include "ui/menu.h"
#include "ui/key_view.h"
#include "ui/help_view.h"

#include <locale.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <curses.h>

/**
 * @brief Print command-line usage help to standard output and return.
 */
static void print_cli_help(const char *prog_name)
{
    printf("Usage: %s [OPTION]\n\n", prog_name ? prog_name : GT_PROJECT_NAME);
    printf("%s (%s) - %s\n", GT_PROJECT_NAME, GT_VERSION_STRING, GT_PROJECT_DESC);
    printf("A Borland-inspired UTF-8 Text User Interface (TUI) for GnuPG that\n");
    printf("simplifies key management while teaching GPG command-line usage.\n\n");
    printf("Options:\n");
    printf("  -h, --help      Display this help message and exit\n");
    printf("  -V, --version   Display version and build metadata and exit\n\n");
    printf("TUI Keybindings:\n");
    printf("  F9  / Ctrl+T    Activate top menu bar\n");
    printf("  Alt+<Letter>    Open menu directly (Alt+F, E, K, C, S, H)\n");
    printf("  F1  / Ctrl+G    Open built-in Help & GPG CLI Reference\n");
    printf("  F10 / F12       Quit application (also Ctrl+Q or Alt+X)\n");
    printf("  F11             Reserved for window manager fullscreen (ignored)\n\n");
    printf("See 'man 1 gt' for complete documentation.\n");
}

/**
 * @brief Draw a centered welcome box in the client workspace when running in full resolution.
 *
 * Provides a clean Borland Turbo Vision framed card showing version, status,
 * and key navigation hints.
 *
 * @param[in] layout Current layout dimensions.
 */
static void draw_welcome_dialog(const ui_layout_t *layout)
{
    if (!layout || !layout->is_full_featured) {
        return;
    }

    int box_width  = 60;
    int box_height = 11;
    int box_x = (layout->cols - box_width) / 2;
    int box_y = layout->client_top + (layout->client_height - box_height) / 2;

    if (box_x < 1 || box_y < layout->client_top) {
        return;
    }

    /* Draw UEI-tema active framed welcome box (amber/gold border, chalk-white title) */
    ui_draw_framed_box(box_y, box_x, box_height, box_width,
                       " gt - GPG Text User Interface ", true);

    /* Body text */
    char ver_buf[64];
    snprintf(ver_buf, sizeof(ver_buf), "Version %s", GT_VERSION_STRING);
    int ver_x = box_x + (box_width - (int)strlen(ver_buf)) / 2;
    attron(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvaddstr(box_y + 2, ver_x, ver_buf);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);

    const char *msg1 = "Press F9 (or Ctrl+T) or click top bar for Menus";
    const char *msg2 = "Alt+K: Key Manager  |  Alt+S -> C: Color Themes";
    const char *msg3 = "Watch the 'GPG $' bar below to learn GPG commands!";
    const char *msg4 = "F1 / Ctrl+G: Built-in Help  |  F10 / F12 / Ctrl+Q: Quit";

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    mvaddstr(box_y + 4, box_x + (box_width - (int)strlen(msg1)) / 2, msg1);
    mvaddstr(box_y + 5, box_x + (box_width - (int)strlen(msg2)) / 2, msg2);
    mvaddstr(box_y + 6, box_x + (box_width - (int)strlen(msg3)) / 2, msg3);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    attron(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvaddstr(box_y + 8, box_x + (box_width - (int)strlen(msg4)) / 2, msg4);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
}

/**
 * @brief Dispatch action selected from menus and display execution result.
 *
 * @param[in] action Selected menu action identifier.
 * @return false if the application should terminate, true to continue.
 */
static bool handle_menu_action(ui_menu_action_t action)
{
    switch (action) {
        case MENU_ACTION_FILE_EXIT:
            return false;

        case MENU_ACTION_FILE_NEW:
            ui_status_set(UI_STATUS_INFO, "Action: New message buffer opened.");
            break;
        case MENU_ACTION_FILE_OPEN:
            ui_status_set(UI_STATUS_INFO, "Action: Open file selected.");
            break;
        case MENU_ACTION_FILE_SAVE:
            ui_status_set(UI_STATUS_INFO, "Action: Save message selected.");
            break;
        case MENU_ACTION_FILE_COMMAND_LOG:
            gt_key_view_action_preview_cmd();
            break;

        case MENU_ACTION_EDIT_CUT:
            ui_status_set(UI_STATUS_INFO, "Action: Cut to clipboard.");
            break;
        case MENU_ACTION_EDIT_COPY:
            ui_status_set(UI_STATUS_INFO, "Action: Copy to clipboard.");
            break;
        case MENU_ACTION_EDIT_PASTE:
            ui_status_set(UI_STATUS_INFO, "Action: Paste from clipboard.");
            break;
        case MENU_ACTION_EDIT_CLEAR:
            ui_status_set(UI_STATUS_INFO, "Action: Buffer cleared.");
            break;

        case MENU_ACTION_KEYS_LIST_PUB:
            gt_key_view_open(false);
            break;
        case MENU_ACTION_KEYS_LIST_SEC:
            gt_key_view_open(true);
            break;
        case MENU_ACTION_KEYS_SEARCH:
            gt_key_view_open(false);
            break;
        case MENU_ACTION_KEYS_IMPORT:
            gt_key_view_action_import();
            break;
        case MENU_ACTION_KEYS_EXPORT:
            if (!gt_key_view_is_open()) {
                gt_key_view_open(false);
            }
            gt_key_view_action_export();
            break;
        case MENU_ACTION_KEYS_UPDATE:
            if (!gt_key_view_is_open()) {
                gt_key_view_open(false);
            }
            gt_key_view_action_update();
            break;
        case MENU_ACTION_KEYS_DELETE:
            if (!gt_key_view_is_open()) {
                gt_key_view_open(false);
            }
            gt_key_view_action_delete();
            break;
        case MENU_ACTION_KEYS_GENERATE:
            gt_key_view_open(false);
            gt_key_view_action_create();
            break;

        case MENU_ACTION_CRYPTO_ENCRYPT:
            ui_status_set(UI_STATUS_INFO, "Action: Encrypt message dialog.");
            break;
        case MENU_ACTION_CRYPTO_DECRYPT:
            ui_status_set(UI_STATUS_INFO, "Action: Decrypt message dialog.");
            break;
        case MENU_ACTION_CRYPTO_SIGN:
            ui_status_set(UI_STATUS_INFO, "Action: Sign message dialog.");
            break;
        case MENU_ACTION_CRYPTO_VERIFY:
            ui_status_set(UI_STATUS_INFO, "Action: Verify signature dialog.");
            break;

        case MENU_ACTION_SETTINGS_GPG_PATH:
            ui_status_set(UI_STATUS_INFO, "Settings: GPG executable path config.");
            break;
        case MENU_ACTION_SETTINGS_KEYSERVER:
            ui_status_set(UI_STATUS_INFO, "Settings: Keyserver configuration.");
            break;
        case MENU_ACTION_SETTINGS_DISPLAY:
            ui_status_set(UI_STATUS_INFO, "Settings: Display and UI preferences.");
            break;
        case MENU_ACTION_SETTINGS_COLORS:
            ui_colors_show_selector();
            ui_status_set(UI_STATUS_SUCCESS, "Theme active: %s",
                          ui_colors_get_theme_name(ui_colors_get_theme()));
            break;

        case MENU_ACTION_HELP_SHORTCUTS:
            gt_help_show(GT_HELP_TOPIC_SHORTCUTS);
            break;
        case MENU_ACTION_HELP_KEY_MGMT:
            gt_help_show(GT_HELP_TOPIC_KEY_MGMT);
            break;
        case MENU_ACTION_HELP_CLI_GUIDE:
            gt_help_show(GT_HELP_TOPIC_CLI_GUIDE);
            break;
        case MENU_ACTION_HELP_ABOUT:
            gt_help_show_about();
            break;

        case MENU_ACTION_NONE:
        default:
            break;
    }

    return true;
}

int main(int argc, char *argv[])
{
    /* 1. Ensure wide-character / UTF-8 locale and i18n support */
    i18n_init();

    /* 2. Handle standard non-interactive CLI options (--help / --version) */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_cli_help(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "-V") == 0 || strcmp(argv[i], "-v") == 0 ||
            strcmp(argv[i], "--version") == 0) {
            printf("%s %s (built %s %s)\n",
                   GT_PROJECT_NAME, GT_VERSION_STRING,
                   GT_BUILD_DATE, GT_BUILD_TIME);
            return 0;
        }
        fprintf(stderr, "%s: unrecognized option '%s'\nTry '%s --help' for more information.\n",
                GT_PROJECT_NAME, argv[i], argv[0]);
        return 1;
    }

    /* 3. Initialize ncurses screen and mouse click reporting */
    initscr();
    raw();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    mousemask(ALL_MOUSE_EVENTS, NULL);
    mouseinterval(100);

    /* Low ESC delay for responsive Alt+<Key> hotkeys without 1-second lag */
    set_escdelay(25);

    /* 4. Initialize UI subsystems and bind live GPG command observer */
    ui_colors_init();
    ui_status_init();
    ui_menu_init();
    gt_gpg_set_cmd_hook(ui_status_set_command);

    ui_layout_t layout;
    ui_layout_update(&layout);

    ui_status_set(UI_STATUS_INFO, "Welcome to %s %s. Press F1 (Ctrl+G) for Help.",
                  GT_PROJECT_NAME, GT_VERSION_STRING);

    bool running = true;

    /* 5. Main Event Loop */
    while (running) {
        /* Render components */
        ui_desktop_render(&layout);

        if (gt_key_view_is_open()) {
            gt_key_view_render(&layout);
        } else {
            draw_welcome_dialog(&layout);
        }

        ui_status_render(&layout);
        ui_menu_render(&layout);

        refresh();

        /* Read user input */
        int ch = getch();

        /* Handle terminal resize */
        if (ch == KEY_RESIZE) {
            ui_layout_update(&layout);
            if (layout.is_full_featured) {
                ui_status_set(UI_STATUS_INFO, "Resolution: %dx%d (Full Features)", layout.cols, layout.lines);
            } else {
                ui_status_set(UI_STATUS_WARN, "Resolution %dx%d is below 80x24 baseline. Running in compact mode.", layout.cols, layout.lines);
            }
            continue;
        }

        /* Direct global exit shortcut: Ctrl+Q (ASCII 17) */
        if (ch == 17) {
            break;
        }

        /* Handle mouse clicks on top menu bar, dropdown items, status bar & views */
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK) {
                bool consumed = false;
                ui_menu_action_t m_act = ui_menu_handle_mouse(mev.x, mev.y, mev.bstate, &consumed);
                if (m_act != MENU_ACTION_NONE) {
                    running = handle_menu_action(m_act);
                    continue;
                }
                if (consumed) {
                    continue;
                }

                /* Check clicks on bottom status bar shortcut hints */
                const mmask_t click_mask = BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED;
                if ((mev.bstate & click_mask) && layout.is_full_featured && mev.y == layout.status_top) {
                    const char *hints = "F9:Menu | F10/F12:Quit | F1:Help ";
                    int hint_x = layout.cols - (int)strlen(hints) - 1;
                    if (hint_x > 0 && mev.x >= hint_x) {
                        int rel = mev.x - hint_x;
                        if (rel < 8) {
                            ui_menu_activate(0);
                        } else if (rel >= 10 && rel < 23) {
                            running = false;
                        } else if (rel >= 25) {
                            gt_help_show(GT_HELP_TOPIC_SHORTCUTS);
                        }
                        continue;
                    }
                }

                /* Forward mouse click to open Key Manager if active */
                if (gt_key_view_is_open()) {
                    gt_key_view_handle_mouse(&layout, mev.x, mev.y, mev.bstate);
                }
            }
            continue;
        }

        /* Pass key to menu system */
        ui_menu_action_t action = ui_menu_handle_key(ch);
        if (action != MENU_ACTION_NONE) {
            running = handle_menu_action(action);
            continue;
        }

        /* If menu did not consume key and key view is open, handle key view input */
        if (!ui_menu_is_active() && gt_key_view_is_open()) {
            gt_key_view_handle_key(ch);
        }
    }

    /* 6. Clean up ncurses environment before returning to shell */
    endwin();

    return 0;
}
