/**
 * @file main.c
 * @brief Entry point, CLI flag handler, and main event loop for gt.
 *
 * Sets up the UTF-8 environment, handles standard --help/--version CLI flags,
 * initializes ncursesw with the UEI-tema color palette, hooks GPG command
 * execution into the educational command bar above the status line, and routes
 * keyboard and mouse events across menus, the Markdown editor, Key Manager,
 * Crypto dialogs, and Help modals.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "version.h"
#include "i18n.h"
#include "config.h"
#include "gpg/gpg_cmd.h"
#include "gpg/gpg_runner.h"
#include "ui/colors.h"
#include "ui/layout.h"
#include "ui/status.h"
#include "ui/menu.h"
#include "ui/key_view.h"
#include "ui/editor.h"
#include "ui/crypto_view.h"
#include "ui/settings_view.h"
#include "ui/help_view.h"

#include <locale.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <curses.h>

/**
 * @brief Print command-line usage help to standard output and return.
 */
static void print_cli_help(const char *prog_name)
{
    printf("Usage: %s [OPTION]\n\n", prog_name ? prog_name : GT_PROJECT_NAME);
    printf("%s (%s) - %s\n", GT_PROJECT_NAME, GT_VERSION_STRING, GT_PROJECT_DESC);
    printf("A Borland/UEI-styled UTF-8 Text User Interface (TUI) for GnuPG with a\n");
    printf("Markdown-aware editor that teaches GPG command-line usage live.\n\n");
    printf("Options:\n");
    printf("  -h, --help      Display this help message and exit\n");
    printf("  -V, --version   Display version and build metadata and exit\n\n");
    printf("TUI Keybindings:\n");
    printf("  F9  / Ctrl+T    Activate top menu bar\n");
    printf("  Alt+<Letter>    Open menu directly (Alt+F, M, K, S, H)\n");
    printf("  Ctrl+N / O / S  New / Open / Save Markdown or PGP message\n");
    printf("  Ctrl+R / D      Encrypt / Decrypt message\n");
    printf("  Ctrl+B / Y      Sign / Verify message\n");
    printf("  F1  / Ctrl+G    Open built-in Help & GPG CLI Reference\n");
    printf("  F10 / F12       Quit application (also Ctrl+Q or Alt+X)\n");
    printf("  F11             Reserved for window manager fullscreen (ignored)\n\n");
    printf("See 'man 1 gt' for complete documentation.\n");
}

/**
 * @brief Draw a centered welcome box in the client workspace when running in full resolution.
 *
 * @param[in] layout Current layout dimensions.
 */
static void draw_welcome_dialog(const ui_layout_t *layout)
{
    if (!layout || !layout->is_full_featured) {
        return;
    }

    int box_width  = (layout->cols >= 74) ? 72 : (layout->cols - 2);
    int box_height = 12;
    int box_x = (layout->cols - box_width) / 2;
    int box_y = layout->client_top + (layout->client_height - box_height) / 2;

    if (box_width < 20 || box_x < 1 || box_y < layout->client_top) {
        return;
    }

    /* Draw UEI-tema active framed welcome box (amber/gold border, chalk-white title) */
    ui_draw_framed_box(box_y, box_x, box_height, box_width,
                       " gt - GPG Text User Interface ", true);

    int inner_w = box_width - 4; /* 1 border + 1 padding space on each side */

    char ver_buf[64];
    snprintf(ver_buf, sizeof(ver_buf), "Version %s", GT_VERSION_STRING);
    int ver_len = (int)strlen(ver_buf);
    if (ver_len > inner_w) ver_len = inner_w;
    int ver_x = box_x + (box_width - ver_len) / 2;
    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvaddnstr(box_y + 2, ver_x, ver_buf, inner_w);

    const char *msgs[4] = {
        "Enter / Ctrl+N: Open Editor (.txt/.md)  |  Ctrl+O: Open File",
        "Ctrl+R: Encrypt | Ctrl+D: Decrypt | Ctrl+B: Sign | Ctrl+Y: Verify",
        "Alt+K: Key Manager  |  Alt+S -> C: Color Themes",
        "Watch the 'GPG $' bar below to learn GPG commands!"
    };
    const char *msg5 = "F9 / Ctrl+T: Menu  |  F1 / Ctrl+G: Help  |  F10 / F12: Quit";

    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int i = 0; i < 4; i++) {
        int mlen = (int)strlen(msgs[i]);
        if (mlen > inner_w) mlen = inner_w;
        int mx = box_x + (box_width - mlen) / 2;
        if (mx < box_x + 2) mx = box_x + 2;
        mvaddnstr(box_y + 4 + i, mx, msgs[i], inner_w);
    }

    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    int m5len = (int)strlen(msg5);
    if (m5len > inner_w) m5len = inner_w;
    int m5x = box_x + (box_width - m5len) / 2;
    if (m5x < box_x + 2) m5x = box_x + 2;
    mvaddnstr(box_y + 9, m5x, msg5, inner_w);
    attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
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
            if (!gt_editor_confirm_discard("Quit gt and discard unsaved editor changes?")) {
                ui_status_set(UI_STATUS_INFO, "Exit cancelled (unsaved changes kept).");
                return true;
            }
            return false;

        case MENU_ACTION_FILE_NEW:
            gt_key_view_close();
            gt_editor_action_new();
            break;
        case MENU_ACTION_FILE_OPEN:
            gt_key_view_close();
            gt_editor_action_open();
            break;
        case MENU_ACTION_FILE_SAVE:
            gt_key_view_close();
            gt_editor_open();
            gt_editor_action_save();
            break;
        case MENU_ACTION_FILE_ENCRYPT:
            gt_crypto_action_encrypt_file();
            break;
        case MENU_ACTION_FILE_DECRYPT:
            gt_crypto_action_decrypt_file();
            break;
        case MENU_ACTION_FILE_SIGN:
            gt_crypto_action_sign_file();
            break;
        case MENU_ACTION_FILE_VERIFY:
            gt_crypto_action_verify_file();
            break;
        case MENU_ACTION_FILE_COMMAND_LOG:
            gt_key_view_action_preview_cmd();
            break;

        case MENU_ACTION_KEYS_LIST_PUB:
            gt_editor_close();
            gt_key_view_open(false);
            break;
        case MENU_ACTION_KEYS_LIST_SEC:
            gt_editor_close();
            gt_key_view_open(true);
            break;
        case MENU_ACTION_KEYS_SEARCH:
            gt_editor_close();
            gt_key_view_open(false);
            break;
        case MENU_ACTION_KEYS_IMPORT:
            gt_key_view_action_import();
            break;
        case MENU_ACTION_KEYS_EXPORT:
            gt_editor_close();
            if (!gt_key_view_is_open()) {
                gt_key_view_open(false);
            }
            gt_key_view_action_export();
            break;
        case MENU_ACTION_KEYS_EXPORT_SEC:
            gt_editor_close();
            gt_key_view_open(true);
            gt_key_view_action_export_secret();
            break;
        case MENU_ACTION_KEYS_REVOKE:
            gt_editor_close();
            if (!gt_key_view_is_open()) {
                gt_key_view_open(true);
            }
            gt_key_view_action_revoke();
            break;
        case MENU_ACTION_KEYS_UPDATE:
            gt_editor_close();
            if (!gt_key_view_is_open()) {
                gt_key_view_open(false);
            }
            gt_key_view_action_update();
            break;
        case MENU_ACTION_KEYS_DELETE:
            gt_editor_close();
            if (!gt_key_view_is_open()) {
                gt_key_view_open(false);
            }
            gt_key_view_action_delete();
            break;
        case MENU_ACTION_KEYS_GENERATE:
            gt_editor_close();
            gt_key_view_open(false);
            gt_key_view_action_create();
            break;

        case MENU_ACTION_MSG_ENCRYPT:
            gt_crypto_action_encrypt();
            break;
        case MENU_ACTION_MSG_DECRYPT:
            gt_crypto_action_decrypt();
            break;
        case MENU_ACTION_MSG_SIGN:
            gt_crypto_action_sign();
            break;
        case MENU_ACTION_MSG_VERIFY:
            gt_crypto_action_verify();
            break;

        case MENU_ACTION_SETTINGS_GPG_PATH:
            gt_settings_show(0);
            break;
        case MENU_ACTION_SETTINGS_KEYSERVER:
            gt_settings_show(1);
            break;
        case MENU_ACTION_SETTINGS_DISPLAY:
            gt_settings_show(3);
            break;
        case MENU_ACTION_SETTINGS_COLORS:
            ui_colors_show_selector();
            {
                gt_config_t *cfg = gt_config_get();
                cfg->theme = (int)ui_colors_get_theme();
                gt_config_save();
            }
            ui_status_set(UI_STATUS_SUCCESS, "Theme active: %s",
                          ui_colors_get_theme_name(ui_colors_get_theme()));
            break;

        case MENU_ACTION_HELP_SHORTCUTS:
            gt_help_show(GT_HELP_TOPIC_SHORTCUTS);
            break;
        case MENU_ACTION_HELP_KEY_MGMT:
            gt_help_show(GT_HELP_TOPIC_KEY_MGMT);
            break;
        case MENU_ACTION_HELP_EDITOR_CRYPTO:
            gt_help_show(GT_HELP_TOPIC_EDITOR_CRYPTO);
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
#ifdef __linux__
    /* Security hardening: prevent core dumps containing passphrases/plaintext */
    (void)prctl(PR_SET_DUMPABLE, 0);
#endif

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

    /*
     * Explicitly disable POSIX extended input processing (IEXTEN / VLNEXT)
     * so the Linux TTY driver never intercepts Ctrl+V (0x16) as literal-next.
     */
    struct termios orig_tio;
    bool have_orig_tio = (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &orig_tio) == 0);
    if (have_orig_tio) {
        struct termios raw_tio = orig_tio;
        raw_tio.c_lflag &= ~(tcflag_t)IEXTEN;
        raw_tio.c_iflag &= ~(tcflag_t)(IXON | IXOFF);
#ifdef VLNEXT
        raw_tio.c_cc[VLNEXT] = _POSIX_VDISABLE;
#endif
#ifdef VDISCARD
        raw_tio.c_cc[VDISCARD] = _POSIX_VDISABLE;
#endif
        tcsetattr(STDIN_FILENO, TCSANOW, &raw_tio);
    }
    mousemask(ALL_MOUSE_EVENTS | REPORT_MOUSE_POSITION, NULL);
    mouseinterval(100);

    /* Low ESC delay for responsive Alt+<Key> hotkeys without 1-second lag */
    set_escdelay(25);

    /* 4. Load persisted settings & initialize UI subsystems */
    gt_config_load();
    const gt_config_t *cfg = gt_config_get();
    gt_gpg_set_binary(cfg->gpg_path);

    ui_colors_init();
    ui_colors_apply_theme((ui_theme_id_t)cfg->theme);
    ui_status_init();
    ui_menu_init();
    gt_editor_init();
    gt_editor_set_wrap_col(cfg->wrap_col);
    gt_editor_set_markdown_mode(cfg->markdown_default);
    gt_gpg_set_cmd_hook(ui_status_set_command);

    ui_layout_t layout;
    ui_layout_update(&layout);

    ui_status_set(UI_STATUS_INFO, "Welcome to %s %s. Press Enter for Editor, F1 for Help.",
                  GT_PROJECT_NAME, GT_VERSION_STRING);

    bool running = true;

    /* 5. Main Event Loop */
    while (running) {
        /* Render workspace and active view */
        ui_desktop_render(&layout);

        if (gt_key_view_is_open()) {
            gt_key_view_render(&layout);
        } else if (gt_editor_is_open()) {
            gt_editor_render(&layout);
        } else {
            draw_welcome_dialog(&layout);
        }

        ui_status_render(&layout);
        ui_menu_render(&layout);

        /* Show blinking hardware cursor only when actively editing text */
        if (gt_editor_is_open() && !ui_menu_is_active()) {
            gt_editor_place_cursor(&layout);
            curs_set(1);
        } else {
            curs_set(0);
        }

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
            if (gt_editor_confirm_discard("Quit gt and discard unsaved editor changes?")) {
                break;
            }
            ui_status_set(UI_STATUS_INFO, "Exit cancelled (unsaved changes kept).");
            continue;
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
                            if (gt_editor_confirm_discard("Quit gt and discard unsaved editor changes?")) {
                                running = false;
                            } else {
                                ui_status_set(UI_STATUS_INFO, "Exit cancelled (unsaved changes kept).");
                            }
                        } else if (rel >= 25) {
                            gt_help_show(GT_HELP_TOPIC_SHORTCUTS);
                        }
                        continue;
                    }
                }

                /* Forward mouse click to open Key Manager, Editor, or Welcome card */
                if (gt_key_view_is_open()) {
                    gt_key_view_handle_mouse(&layout, mev.x, mev.y, mev.bstate);
                } else if (gt_editor_is_open()) {
                    gt_editor_handle_mouse(&layout, mev.x, mev.y, mev.bstate);
                } else if ((mev.bstate & click_mask) &&
                           mev.y >= layout.client_top && mev.y <= layout.client_bottom) {
                    gt_editor_open();
                    ui_status_set(UI_STATUS_INFO, "Markdown Editor opened. Type message or press Ctrl+O to load file.");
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
        if (ui_menu_is_active()) {
            continue;
        }

        /* Route input to active view (Key Manager, Markdown Editor, or Desktop) */
        if (gt_key_view_is_open()) {
            /* Allow quick global Ctrl shortcuts to jump from Key Manager to Editor/Crypto */
            if (ch == 14)      handle_menu_action(MENU_ACTION_FILE_NEW);
            else if (ch == 15) handle_menu_action(MENU_ACTION_FILE_OPEN);
            else if (ch == 18) handle_menu_action(MENU_ACTION_CRYPTO_ENCRYPT);
            else if (ch == 4)  handle_menu_action(MENU_ACTION_CRYPTO_DECRYPT);
            else               gt_key_view_handle_key(ch);
        } else if (gt_editor_is_open()) {
            gt_editor_handle_key(ch);
        } else {
            /* Desktop welcome screen shortcuts */
            if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == 'e' || ch == 'E') {
                gt_editor_open();
                ui_status_set(UI_STATUS_INFO,
                              "Markdown Editor opened. Type text or press Ctrl+O to open a file.");
            } else if (ch == 14) {
                handle_menu_action(MENU_ACTION_FILE_NEW);
            } else if (ch == 15) {
                handle_menu_action(MENU_ACTION_FILE_OPEN);
            } else if (ch == 19) {
                handle_menu_action(MENU_ACTION_FILE_SAVE);
            } else if (ch == 18) {
                handle_menu_action(MENU_ACTION_CRYPTO_ENCRYPT);
            } else if (ch == 4) {
                handle_menu_action(MENU_ACTION_CRYPTO_DECRYPT);
            } else if (ch == 2) {
                handle_menu_action(MENU_ACTION_CRYPTO_SIGN);
            } else if (ch == 25) {
                handle_menu_action(MENU_ACTION_CRYPTO_VERIFY);
            }
        }
    }

    /* 6. Clean up editor memory and ncurses environment before returning to shell */
    gt_editor_free();
    if (have_orig_tio) {
        tcsetattr(STDIN_FILENO, TCSANOW, &orig_tio);
    }
    curs_set(1);
    endwin();

    return 0;
}
