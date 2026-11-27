/**
 * @file help_view.c
 * @brief Implementation of the built-in multi-topic Help viewer and About box.
 *
 * Renders Borland Turbo Vision framed help dialogs with topic tabs and
 * keyboard scrolling. All topics are maintained in sync with the gt(1)
 * nroff/groff manual page.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/help_view.h"
#include "ui/colors.h"
#include "ui/status.h"
#include "version.h"

#include <stdio.h>
#include <string.h>
#include <curses.h>

/* ========================================================================= */
/* Topic 1: Global Shortcuts, Byobu/Multiplexer Keys & Screen Layout         */
/* ========================================================================= */
static const char *const s_help_shortcuts[] = {
    "=== GLOBAL KEYBOARD SHORTCUTS ===",
    "",
    "  Action              Primary Key    Multiplexer / Byobu Alt",
    "  ------------------  -------------  -----------------------",
    "  Activate Menu Bar   F9             Ctrl+T",
    "  Quit Application    F10 or F12     Ctrl+Q or Alt+X",
    "  Open Built-in Help  F1             Ctrl+G",
    "  WM Fullscreen       F11            (Reserved - ignored by gt)",
    "",
    "=== DIRECT MENU ACCESS (ALT + FIRST LETTER) ===",
    "",
    "  Every top-level menu starts with a unique letter:",
    "    Alt+F : File      (New, Open, Save, Command Log, Exit)",
    "    Alt+E : Edit      (Cut, Copy, Paste, Clear Buffer)",
    "    Alt+K : Keys      (Public/Secret Keys, Import, Export, Generate)",
    "    Alt+C : Crypto    (Encrypt, Decrypt, Sign, Verify)",
    "    Alt+S : Settings  (GPG Path, Keyserver, Display, Color Themes)",
    "    Alt+H : Help      (Shortcuts, Key Management, GPG CLI, About)",
    "",
    "  Color Themes: UEI-tema is active by default (Navy, Sun-Yellow,",
    "  Forest Green, Amber). Open Alt+S -> C to live-preview 8 themes!",
    "",
    "  Inside active menus: Left/Right switches menus, Up/Down selects",
    "  items, Enter or highlighted letter executes, Esc/F9 closes.",
    "  Mouse Support: Click any top-bar menu title to open its dropdown,",
    "  click any dropdown item to execute it, or click outside to close.",
    "",
    "=== SCREEN LAYOUT & SCALING (80x24 BASELINE) ===",
    "",
    "  Row 0        : Top Menu Bar with application name & version.",
    "  Workspace    : Main Borland desktop, Key Manager, and dialogs.",
    "  Row LINES-2  : Live GPG Command Bar ('GPG $ ...') showing the",
    "                 latest executed gpg command so you learn the CLI!",
    "  Row LINES-1  : Bottom Status Line showing the result of the last",
    "                 operation and quick shortcut hints.",
    "",
    "  80x24 Rule   : Full features are enabled at 80x24 or larger.",
    "                 Below 80x24, gt enters Compact Mode and hides",
    "                 secondary hints/bars to preserve workspace room."
};

/* ========================================================================= */
/* Topic 2: Key Management System & File Dialog                              */
/* ========================================================================= */
static const char *const s_help_key_mgmt[] = {
    "=== KEY LISTING, NAVIGATION & MULTI-SELECTION ===",
    "",
    "  Open via Alt+K -> 'List Public Keys' or 'List Secret Keys'.",
    "    Up / Down / j / k : Move highlight cursor across keys.",
    "    PgUp / PgDn       : Scroll key list by page (Home/End for ends).",
    "    Insert (Ins)      : Toggle [*] selection on key & move down.",
    "    Space             : Toggle [*] selection on current key.",
    "    + / - / *         : Select all (+), Clear all (-), Invert (*).",
    "",
    "  Note: Batch actions (Update, Export, Delete, Trust, Sign) operate",
    "  on ALL [*] selected keys, or on the cursor key if none are marked.",
    "",
    "=== KEY MANAGER ACTIONS ===",
    "",
    "    [U] / Enter : Update Key Information (change key metadata):",
    "                    1 = Add / Update User ID (Name, Email, Comment)",
    "                    2 = Revoke a Secondary User ID",
    "                    3 = Change Expiration Date (Key & Subkeys) [Batch]",
    "                    4 = Change Owner Trust (1..5)              [Batch]",
    "                    5 = Add New Subkey (encr / sign / auth)",
    "    [E] Export  : Export selected key(s) into an ASCII-armored (.asc)",
    "                  bundle file via the File Dialog.",
    "    [D] / Del   : Delete selected key(s) ([y] current keyring view,",
    "                  or [a] delete both Secret + Public keys).",
    "    [C] Create  : Generate a new RSA-3072 GPG keypair.",
    "    [I] Import  : Import key file (*.asc / keyring) via File Dialog.",
    "    [T] Trust   : Set Owner Trust (1=Undef..5=Ultimate) on selection.",
    "    [S] Sign    : Sign selected key(s) with your local secret key.",
    "    [R] Revoke  : Generate a revocation certificate (<ID>-revoke.asc).",
    "    [P] Preview : Open modal showing the full latest GPG command.",
    "    [Esc]       : Close Key Manager and return to desktop.",
    "",
    "=== FILE DIALOG NAVIGATION ===",
    "",
    "  Used whenever importing, exporting, opening, or saving files:",
    "    Tab / Shift+Tab : Cycle focus between Directory/File List,",
    "                      File Name input, [Open]/[Save], and [Cancel].",
    "    Up / Down       : Highlight entries (PgUp/PgDn for pages).",
    "    Enter on [dir]  : Enter subdirectory or parent directory [..].",
    "    Enter on file   : Populate File Name and jump to [Open]/[Save].",
    "    File Name box   : Type or edit relative or absolute file paths.",
    "    Esc             : Cancel file selection."
};

/* ========================================================================= */
/* Topic 3: Educational GPG Command-Line Guide                               */
/* ========================================================================= */
static const char *const s_help_cli_guide[] = {
    "=== LEARNING GPG WITH GT ===",
    "",
    "  Every time gt performs an action, the exact command executed is",
    "  shown on the 'GPG $' line right above the bottom status bar",
    "  (and in File -> Command Log / [P]review).",
    "",
    "=== EQUIVALENT GPG CLI COMMANDS ===",
    "",
    "  1. List Public / Secret Keys:",
    "     gpg --list-keys --fingerprint",
    "     gpg --list-secret-keys --fingerprint",
    "",
    "  2. Create a New Keypair:",
    "     gpg --quick-generate-key \"Name <email>\" rsa3072 default 1y",
    "     gpg --batch --status-fd 3 --gen-key < params.txt",
    "",
    "  3. Import & Batch Export Keys (Single or Multiple Selected):",
    "     gpg --import keyfile.asc",
    "     gpg --armor --output keys.asc --export <FPR1> [<FPR2> ...]",
    "     gpg --armor --output sec.asc --export-secret-keys <FPR1> [...]",
    "",
    "  4. Update / Change Key Information:",
    "     Add UID     : gpg --quick-add-uid <FPR> \"Name (Note) <email>\"",
    "     Primary UID : gpg --quick-set-primary-uid <FPR> \"Name <email>\"",
    "     Revoke UID  : gpg --quick-revoke-uid <FPR> \"Old <email>\"",
    "     Set Expire  : gpg --quick-set-expire <FPR> 2y",
    "     Subkey Exp  : gpg --quick-set-expire <FPR> 2y '*'",
    "     Add Subkey  : gpg --quick-add-key <FPR> rsa3072 encr 1y",
    "",
    "  5. Set Owner Trust (Single or Batch via Pipe, 1..5):",
    "     printf \"<FPR1>:5:\\n<FPR2>:4:\\n\" | gpg --import-ownertrust",
    "",
    "  6. Sign Keys / Delete Selected Keys / Revoke:",
    "     gpg --default-key <SIGNER_FPR> --quick-sign-key <TARGET_FPR>",
    "     gpg --batch --yes --delete-secret-keys <FPR1> [<FPR2> ...]",
    "     gpg --batch --yes --delete-keys <FPR1> [<FPR2> ...]",
    "     gpg --output revoke.asc --gen-revoke <FINGERPRINT>",
    "",
    "=== KEY CAPABILITY FLAGS ===",
    "",
    "  [E] Encrypt   [S] Sign data   [C] Certify keys   [A] Authenticate"
};

static const char *const s_topic_titles[GT_HELP_TOPIC_COUNT] = {
    "1: Shortcuts & Layout",
    "2: Key Mgmt & Files",
    "3: GPG CLI Guide"
};

const char *gt_help_get_topic_title(gt_help_topic_t topic)
{
    if (topic < 0 || topic >= GT_HELP_TOPIC_COUNT) {
        return NULL;
    }
    return s_topic_titles[topic];
}

const char *const *gt_help_get_topic_content(gt_help_topic_t topic, int *out_line_count)
{
    if (out_line_count) {
        *out_line_count = 0;
    }

    switch (topic) {
        case GT_HELP_TOPIC_SHORTCUTS:
            if (out_line_count) {
                *out_line_count = (int)(sizeof(s_help_shortcuts) / sizeof(s_help_shortcuts[0]));
            }
            return s_help_shortcuts;

        case GT_HELP_TOPIC_KEY_MGMT:
            if (out_line_count) {
                *out_line_count = (int)(sizeof(s_help_key_mgmt) / sizeof(s_help_key_mgmt[0]));
            }
            return s_help_key_mgmt;

        case GT_HELP_TOPIC_CLI_GUIDE:
            if (out_line_count) {
                *out_line_count = (int)(sizeof(s_help_cli_guide) / sizeof(s_help_cli_guide[0]));
            }
            return s_help_cli_guide;

        default:
            return NULL;
    }
}

/**
 * @brief Draw a clean single-line border around a rectangular window area on stdscr.
 */
static void draw_box_frame(int y, int x, int h, int w, const char *title)
{
    ui_draw_framed_box(y, x, h, w, title, true);
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
}

void gt_help_show(gt_help_topic_t initial_topic)
{
    gt_help_topic_t cur_topic = initial_topic;
    if (cur_topic < 0 || cur_topic >= GT_HELP_TOPIC_COUNT) {
        cur_topic = GT_HELP_TOPIC_SHORTCUTS;
    }

    int scroll = 0;
    bool open = true;

    while (open) {
        int term_lines = 0, term_cols = 0;
        getmaxyx(stdscr, term_lines, term_cols);

        int win_w = (term_cols > 78) ? 76 : (term_cols - 2);
        int win_h = (term_lines > 22) ? 20 : (term_lines - 2);
        if (win_w < 20 || win_h < 8) {
            ui_status_set(UI_STATUS_WARN, "Terminal too small to open Help viewer.");
            return;
        }

        int win_x = (term_cols - win_w) / 2;
        int win_y = (term_lines - win_h) / 2;

        int total_lines = 0;
        const char *const *lines = gt_help_get_topic_content(cur_topic, &total_lines);
        int body_top = win_y + 3;
        int body_h = win_h - 5;
        if (body_h < 2) body_h = 2;

        int max_scroll = (total_lines > body_h) ? (total_lines - body_h) : 0;
        if (scroll > max_scroll) scroll = max_scroll;
        if (scroll < 0) scroll = 0;

        /* Paint window surface */
        attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        for (int r = 0; r < win_h; r++) {
            move(win_y + r, win_x);
            for (int c = 0; c < win_w; c++) {
                addch(' ');
            }
        }

        draw_box_frame(win_y, win_x, win_h, win_w, " gt Built-in Help & GPG Reference ");

        /* Render Topic Tabs on row win_y + 1 */
        move(win_y + 1, win_x + 2);
        for (int t = 0; t < GT_HELP_TOPIC_COUNT; t++) {
            const char *ttitle = gt_help_get_topic_title((gt_help_topic_t)t);
            if ((gt_help_topic_t)t == cur_topic) {
                attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
                printw(" [%s] ", ttitle);
                attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
                attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            } else {
                printw("  %s  ", ttitle);
            }
        }

        /* Horizontal separator under tabs in UEI forest-green */
        attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
        mvaddch(win_y + 2, win_x, ACS_LTEE);
        for (int c = 0; c < win_w - 2; c++) addch(ACS_HLINE);
        mvaddch(win_y + 2, win_x + win_w - 1, ACS_RTEE);

        /* Render scrollable help lines */
        int text_max_w = win_w - 4;
        for (int i = 0; i < body_h; i++) {
            int idx = scroll + i;
            if (idx < total_lines && lines[idx]) {
                const char *ln = lines[idx];
                bool is_heading = (strncmp(ln, "===", 3) == 0);
                attrset(is_heading
                        ? (COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD)
                        : COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
                mvprintw(body_top + i, win_x + 2, "%.*s", text_max_w, ln);
            }
        }

        /* Bottom separator and navigation hint footer */
        int footer_y = win_y + win_h - 2;
        attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
        mvaddch(footer_y - 1, win_x, ACS_LTEE);
        for (int c = 0; c < win_w - 2; c++) addch(ACS_HLINE);
        mvaddch(footer_y - 1, win_x + win_w - 1, ACS_RTEE);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
        mvprintw(footer_y, win_x + 2,
                 "1-3/Tab/Left/Right: Topic | Up/Dn/PgUp/PgDn: Scroll (%d/%d) | Esc: Close",
                 (total_lines > 0) ? (scroll + 1) : 0, total_lines);
        attrset(A_NORMAL);

        refresh();

        int ch = getch();
        switch (ch) {
            case 27: /* Esc */
            case 'q':
            case 'Q':
            case '\n':
            case KEY_ENTER:
                open = false;
                break;

            case '1':
                cur_topic = GT_HELP_TOPIC_SHORTCUTS;
                scroll = 0;
                break;
            case '2':
                cur_topic = GT_HELP_TOPIC_KEY_MGMT;
                scroll = 0;
                break;
            case '3':
                cur_topic = GT_HELP_TOPIC_CLI_GUIDE;
                scroll = 0;
                break;

            case '\t':
            case KEY_RIGHT:
                cur_topic = (gt_help_topic_t)((cur_topic + 1) % GT_HELP_TOPIC_COUNT);
                scroll = 0;
                break;

            case KEY_BTAB:
            case KEY_LEFT:
                cur_topic = (gt_help_topic_t)((cur_topic + GT_HELP_TOPIC_COUNT - 1) % GT_HELP_TOPIC_COUNT);
                scroll = 0;
                break;

            case KEY_UP:
            case 'k':
                if (scroll > 0) scroll--;
                break;

            case KEY_DOWN:
            case 'j':
                if (scroll < max_scroll) scroll++;
                break;

            case KEY_PPAGE:
                scroll -= body_h;
                if (scroll < 0) scroll = 0;
                break;

            case KEY_NPAGE:
            case ' ':
                scroll += body_h;
                if (scroll > max_scroll) scroll = max_scroll;
                break;

            case KEY_HOME:
                scroll = 0;
                break;

            case KEY_END:
                scroll = max_scroll;
                break;

            default:
                break;
        }
    }

    ui_status_set(UI_STATUS_INFO, "Closed Help viewer. Press F1 (or Ctrl+G) anytime for help.");
}

void gt_help_show_about(void)
{
    int term_lines = 0, term_cols = 0;
    getmaxyx(stdscr, term_lines, term_cols);

    int win_w = (term_cols > 62) ? 60 : (term_cols - 2);
    int win_h = 13;
    if (win_w < 24 || term_lines < win_h + 2) {
        ui_status_set(UI_STATUS_INFO, "%s %s - %s", GT_PROJECT_NAME, GT_VERSION_STRING, GT_PROJECT_DESC);
        return;
    }

    int win_x = (term_cols - win_w) / 2;
    int win_y = (term_lines - win_h) / 2;

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int r = 0; r < win_h; r++) {
        move(win_y + r, win_x);
        for (int c = 0; c < win_w; c++) addch(' ');
    }

    draw_box_frame(win_y, win_x, win_h, win_w, " About gt ");

    attron(A_BOLD);
    mvprintw(win_y + 2, win_x + 4, "%s - %s", GT_PROJECT_NAME, GT_PROJECT_DESC);
    attroff(A_BOLD);

    mvprintw(win_y + 3, win_x + 4, "Version : %s", GT_VERSION_STRING);
    mvprintw(win_y + 4, win_x + 4, "Built   : %s %s", GT_BUILD_DATE, GT_BUILD_TIME);
    mvprintw(win_y + 5, win_x + 4, "Author  : Anders Sikvall");
    mvaddstr(win_y + 7, win_x + 4, "An intuitive UTF-8 ncursesw TUI for GnuPG designed");
    mvaddstr(win_y + 8, win_x + 4, "to simplify key management & teach the GPG CLI.");
    mvaddstr(win_y + 9, win_x + 4, "Manual  : man 1 gt   |   Help : F1 / Ctrl+G");

    attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
    mvaddstr(win_y + 11, win_x + (win_w - 10) / 2, " [  OK  ] ");
    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    refresh();
    getch();
    ui_status_set(UI_STATUS_INFO, "%s version %s.", GT_PROJECT_NAME, GT_VERSION_STRING);
}
