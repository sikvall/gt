/**
 * @file main.c
 * @brief Entry point and main event loop for the gt application.
 *
 * Sets up the UTF-8 environment, initializes ncurses with Borland-style
 * color palette, manages terminal resizing, routes input through the
 * menu and desktop systems, and cleans up resources on exit.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "version.h"
#include "i18n.h"
#include "ui/colors.h"
#include "ui/layout.h"
#include "ui/status.h"
#include "ui/menu.h"

#include <locale.h>
#include <stdbool.h>
#include <string.h>
#include <curses.h>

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

    int box_width  = 58;
    int box_height = 10;
    int box_x = (layout->cols - box_width) / 2;
    int box_y = layout->client_top + (layout->client_height - box_height) / 2;

    if (box_x < 1 || box_y < layout->client_top) {
        return;
    }

    /* Draw box background and frame */
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < box_height; y++) {
        move(box_y + y, box_x);
        for (int x = 0; x < box_width; x++) {
            addch(' ');
        }
    }

    /* Outer border */
    move(box_y, box_x);
    addch(ACS_ULCORNER);
    for (int i = 0; i < box_width - 2; i++) addch(ACS_HLINE);
    addch(ACS_URCORNER);

    for (int y = 1; y < box_height - 1; y++) {
        mvaddch(box_y + y, box_x, ACS_VLINE);
        mvaddch(box_y + y, box_x + box_width - 1, ACS_VLINE);
    }

    move(box_y + box_height - 1, box_x);
    addch(ACS_LLCORNER);
    for (int i = 0; i < box_width - 2; i++) addch(ACS_HLINE);
    addch(ACS_LRCORNER);

    /* Header title */
    const char *title = " gt - GPG Text User Interface ";
    int title_x = box_x + (box_width - (int)strlen(title)) / 2;
    attron(A_BOLD);
    mvaddstr(box_y, title_x, title);
    attroff(A_BOLD);

    /* Body text */
    char ver_buf[64];
    snprintf(ver_buf, sizeof(ver_buf), "Version %s", GT_VERSION_STRING);
    int ver_x = box_x + (box_width - (int)strlen(ver_buf)) / 2;
    mvaddstr(box_y + 2, ver_x, ver_buf);

    const char *msg1 = "Press F9 (or Ctrl+T) to access top menu bar";
    const char *msg2 = "Use Alt+F, Alt+E, Alt+K, Alt+C, Alt+S, Alt+H for menus";
    const char *msg3 = "Press F10 or F12 (or Ctrl+Q, Alt+X) to quit";
    const char *msg4 = "F1 / Ctrl+G: Help  |  F11 is reserved for window manager";

    mvaddstr(box_y + 4, box_x + (box_width - (int)strlen(msg1)) / 2, msg1);
    mvaddstr(box_y + 5, box_x + (box_width - (int)strlen(msg2)) / 2, msg2);
    mvaddstr(box_y + 6, box_x + (box_width - (int)strlen(msg3)) / 2, msg3);
    mvaddstr(box_y + 7, box_x + (box_width - (int)strlen(msg4)) / 2, msg4);

    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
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
            ui_status_set(UI_STATUS_INFO, "Action: Command execution log opened.");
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
            ui_status_set(UI_STATUS_INFO, "Action: Listing public keys (gpg --list-keys).");
            break;
        case MENU_ACTION_KEYS_LIST_SEC:
            ui_status_set(UI_STATUS_INFO, "Action: Listing secret keys (gpg --list-secret-keys).");
            break;
        case MENU_ACTION_KEYS_SEARCH:
            ui_status_set(UI_STATUS_INFO, "Action: Key search dialog.");
            break;
        case MENU_ACTION_KEYS_IMPORT:
            ui_status_set(UI_STATUS_INFO, "Action: Import key dialog.");
            break;
        case MENU_ACTION_KEYS_EXPORT:
            ui_status_set(UI_STATUS_INFO, "Action: Export key dialog.");
            break;
        case MENU_ACTION_KEYS_GENERATE:
            ui_status_set(UI_STATUS_INFO, "Action: Generate keypair dialog.");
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
            ui_status_set(UI_STATUS_INFO, "Settings: Color palette settings.");
            break;

        case MENU_ACTION_HELP_SHORTCUTS:
            ui_status_set(UI_STATUS_INFO, "Help: F9/Ctrl+T: Menu | F10/F12/Ctrl+Q: Quit | F1/Ctrl+G: Help | F11: Reserved");
            break;
        case MENU_ACTION_HELP_CLI_GUIDE:
            ui_status_set(UI_STATUS_INFO, "Help: GPG command-line educational reference.");
            break;
        case MENU_ACTION_HELP_ABOUT:
            ui_status_set(UI_STATUS_INFO, "gt version %s - GPG Text User Interface.", GT_VERSION_STRING);
            break;

        case MENU_ACTION_NONE:
        default:
            break;
    }

    return true;
}

int main(void)
{
    /* 1. Ensure wide-character / UTF-8 locale and i18n support */
    i18n_init();

    /* 2. Initialize ncurses screen */
    initscr();
    raw();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);

    /* Low ESC delay for responsive Alt+<Key> hotkeys without 1-second lag */
    set_escdelay(25);

    /* 3. Initialize UI subsystems */
    ui_colors_init();
    ui_status_init();
    ui_menu_init();

    ui_layout_t layout;
    ui_layout_update(&layout);

    ui_status_set(UI_STATUS_INFO, "Welcome to %s %s. F9:Menu, F10/F12:Quit, F1:Help.", GT_PROJECT_NAME, GT_VERSION_STRING);

    bool running = true;

    /* 4. Main Event Loop */
    while (running) {
        /* Render components */
        ui_desktop_render(&layout);
        draw_welcome_dialog(&layout);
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

        /* Pass key to menu system */
        ui_menu_action_t action = ui_menu_handle_key(ch);
        if (action != MENU_ACTION_NONE) {
            running = handle_menu_action(action);
        }
    }

    /* 5. Clean up ncurses environment before returning to shell */
    endwin();

    return 0;
}
