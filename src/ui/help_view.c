/**
 * @file help_view.c
 * @brief Implementation of the built-in multi-topic Help viewer and About box.
 *
 * Renders UEI-tema framed help dialogs with topic tabs, mouse click tab
 * switching, and keyboard scrolling. All topics are maintained strictly in
 * sync with the gt(1) nroff/groff manual page.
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
    "=== FILE, EDITOR & CRYPTO QUICK SHORTCUTS ===",
    "",
    "  Ctrl+N : New Markdown message     Ctrl+R : Encrypt message",
    "  Ctrl+O : Open file into editor    Ctrl+D : Decrypt message",
    "  Ctrl+S : Save editor buffer       Ctrl+B : Sign message",
    "  Ctrl+X : Cut selection / line     Ctrl+K : Kill line (Unix)",
    "  Ctrl+C : Copy selection / line    Ctrl+V : Paste clipboard",
    "",
    "=== DIRECT MENU ACCESS (ALT + FIRST LETTER) ===",
    "",
    "  Every top-level menu starts with a unique letter (left to right):",
    "    Alt+F : File      (New, Open, Save, Encrypt/Decrypt/Sign/Verify File, Log, Exit)",
    "    Alt+M : Message   (Encrypt, Decrypt, Sign, Verify)",
    "    Alt+K : Keys      (Public/Secret Keys, Import, Export, Generate)",
    "    Alt+S : Settings  (GPG Path, Keyserver, Display, Color Themes)",
    "    Alt+H : Help      (Shortcuts, Key Mgmt, Editor & Crypto, CLI)",
    "",
    "  Color Themes: UEI-tema is active by default (Navy, Sun-Yellow,",
    "  Forest Green, Amber). Open Alt+S -> C to live-preview 8 themes!",
    "",
    "=== SCREEN LAYOUT & SCALING (80x24 BASELINE) ===",
    "",
    "  Row 0        : Top Menu Bar with application name & version.",
    "  Workspace    : Markdown Editor, Key Manager, and modal dialogs.",
    "  Row LINES-2  : Live GPG Command Bar ('GPG $ ...') showing the",
    "                 latest executed gpg command so you learn the CLI!",
    "  Row LINES-1  : Bottom Status Line showing the result of the last",
    "                 operation and quick shortcut hints.",
    "",
    "  80x24 Rule   : Full features are enabled at 80x24 or larger.",
    "                 Below 80x24, gt enters Compact Mode and hides",
    "                 secondary hints/gutters to preserve workspace room."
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
    "    [E] Export  : Export selected key(s) in ASCII-armored (.asc) or",
    "                  binary (.gpg) format via checkbox chooser + File Dialog.",
    "    Keys -> B   : Export Secret Key Backup (--export-secret-keys) in",
    "                  ASCII-armored (.asc) or binary (.gpg) with warning.",
    "    Keys -> R   : Export Revocation Certificate (<ID>-revoke.asc).",
    "    Health Tags : [OK] valid, [<30d] expiring soon, [EXP] expired, [REV] revoked.",
    "    [D] / Del   : Delete selected key(s) ([y] current keyring view,",
    "                  or [a] delete both Secret + Public keys).",
    "    [C] Create  : Generate a new RSA (2048/3072/4096) or Ed25519",
    "                  keypair with interactive preset/calendar expiry.",
    "    [I] Import  : Import any key file (* all files) via File Dialog.",
    "    [T] Trust   : Set Owner Trust (1=Undef..5=Ultimate) on selection.",
    "    [S] Sign    : Sign selected key(s) with your local secret key.",
    "    [R] Revoke  : Generate a revocation certificate (<ID>-revoke.asc).",
    "    [P] Preview : Open scrollable GPG Command History Log (last 50 cmds).",
    "    [Esc]       : Close Key Manager and return to desktop.",
    "",
    "=== DIALOG FORMS & FILE DIALOG NAVIGATION ===",
    "",
    "  All dialogs align field labels on ':' with recessed visual fields:",
    "    Tab / Shift+Tab : Move forward / backward across fields,",
    "                      [ OK ], and [ Cancel ] buttons.",
    "    Left / Right    : Cycle < selector > presets (e.g. Algorithm,",
    "                      Expires: 30d/90d/6m/1y/2y/5y/Never/Custom).",
    "    Expire Date box : Step +/-Day (Arrows), Month ([ ]), Year (< >),",
    "                      or type a custom future YYYY-MM-DD directly.",
    "    Enter on [dir]  : Enter subdirectory or parent directory [..].",
    "    Enter on file   : Populate File Name and jump to [ OK ].",
    "    Esc / [Cancel]  : Cancel dialog without applying changes."
};

/* ========================================================================= */
/* Topic 3: Markdown-Aware Editor & Message Menu Operations                  */
/* ========================================================================= */
static const char *const s_help_editor_crypto[] = {
    "=== FULL-SCREEN UTF-8 TEXT & MARKDOWN EDITOR ===",
    "",
    "  Press Enter on the welcome screen, Ctrl+N (New), or Ctrl+O (Open)",
    "  to open the editor. Defaults to plain text (.txt) with a top column",
    "  ruler and 78-column auto-wrap (Ctrl+W). Press Ctrl+L for Markdown.",
    "",
    "  Live Markdown & OpenPGP Syntax Highlighting:",
    "    # .. ######       : Headings highlighted in Chalk-White & Amber",
    "    ``` / ~~~         : Fenced code blocks highlighted as literal code",
    "    `code`            : Inline code spans highlighted",
    "    **bold** / *ital* : Strong & underlined inline emphasis",
    "    > quote           : Blockquotes highlighted in green",
    "    - / * / 1. / [x]  : Lists & task checkboxes highlighted",
    "    [label](url)      : Markdown hyperlinks highlighted",
    "    -----BEGIN PGP... : OpenPGP armor banners highlighted",
    "",
    "  Editing, Selection & Clipboard Keys:",
    "    Arrows / PgUp / PgDn              : UTF-8 safe cursor navigation",
    "    Home                              : Move cursor to beginning of line",
    "    Ctrl+E / End                      : Move cursor to end of line",
    "    Ctrl+A                            : Select all text in buffer",
    "    Ctrl+Space                        : Set selection mark / anchor",
    "    Shift+Arrows / Shift+Home / End   : Select text range",
    "    Mouse Drag / Double-Click         : Select text range or word",
    "    Ctrl+C                            : Copy selection/line (syncs to OS clipboard)",
    "    Ctrl+X                            : Cut selection/line (syncs to OS clipboard)",
    "    Ctrl+V / Ctrl+Y                   : Paste / Yank clipboard at cursor",
    "    Ctrl+K                            : Kill line (to EOL or kill selection)",
    "    Ctrl+Z / Ctrl+^                   : Undo / Redo edit in buffer",
    "    Ctrl+L                            : Toggle buffer format (.txt <-> .md)",
    "    Ctrl+W                            : Configure text wrap column (default 78) / off",
    "    Ctrl+S                            : Save buffer (.txt / .md / .asc)",
    "    Esc                               : Clear mark or close (prompts if unsaved)",
    "",
    "=== MESSAGE MENU OPERATIONS (ALT+M) ===",
    "",
    "  Message menu operations act directly on the editor buffer",
    "  (bypassing file dialogues; if empty, activates editor for writing).",
    "",
    "  1. Encrypt Message (Ctrl+R / Alt+M -> E):",
    "     Encrypts the marked selection if text is selected (replacing only",
    "     that section), or the entire editor buffer otherwise:",
    "     - Mark multiple [x] public-key recipients with Space/Ins,",
    "       or press F2 to switch to Symmetric passphrase encryption.",
    "     - Offers explicit choice to sign before encrypting ('Sign First' / F3).",
    "     - Outputs ASCII-armored PGP message into the editor.",
    "",
    "  2. Decrypt Message (Ctrl+D / Alt+M -> D):",
    "     Decrypts OpenPGP block(s) directly in the editor buffer while",
    "     preserving any unencrypted text outside the PGP block(s), and",
    "     reports embedded signature verification status if signed.",
    "",
    "  3. Sign Message (Ctrl+B / Alt+M -> S):",
    "     Signs editor text with a local secret key as either human-",
    "     readable Clearsign (--clearsign) or Detached Armored Signature.",
    "",
    "  4. Verify Sign (Ctrl+Y / Alt+M -> V):",
    "     Verifies inline clearsigned text in the editor, a signed file,",
    "     or a detached .sig/.asc signature + data file pair.",
    "",
    "=== FILE OPERATIONS (FILE MENU: ALT+F) ===",
    "",
    "  1. Encrypt File (Alt+F -> E):",
    "     Encrypt any file on disk with checkboxes for Format ([x] ASCII Armor",
    "     (.asc) vs [x] Binary (.gpg)) and Signing ([x] Sign File (inline)",
    "     and/or [x] Detached Signature alongside the encrypted output).",
    "",
    "  2. Decrypt File (Alt+F -> D):",
    "     Decrypt any .asc or .gpg file on disk to a target file, validating",
    "     and displaying any embedded cryptographic signature automatically.",
    "",
    "  3. Sign File (Alt+F -> i):",
    "     Generate a detached armored (.asc), detached binary (.sig), or",
    "     clearsigned file using a chosen local secret key.",
    "",
    "  4. Verify File Signature (Alt+F -> V):",
    "     Verify detached signature (.sig/.asc) or inline signed files."
};

/* ========================================================================= */
/* Topic 4: Educational GPG Command-Line Guide                               */
/* ========================================================================= */
static const char *const s_help_cli_guide[] = {
    "=== LEARNING GPG WITH GT ===",
    "",
    "  Every time gt performs an action, the exact command executed is",
    "  shown on the 'GPG $' line right above the bottom status bar",
    "  (and in File -> Command Log / [P]review).",
    "",
    "=== MESSAGE CRYPTOGRAPHY CLI COMMANDS ===",
    "",
    "  1. Encrypt Message (Public-Key Multi-Recipient & Symmetric):",
    "     gpg --armor --encrypt -r <FPR1> [-r <FPR2> ...] < msg.md",
    "     gpg --armor --local-user <SIGNER> --sign --encrypt -r <FPR>",
    "     gpg --armor --symmetric < msg.md",
    "",
    "  2. Decrypt Message / File:",
    "     gpg --decrypt message.asc",
    "",
    "  3. Sign Message (Clearsign & Detached Signature):",
    "     gpg --local-user <SIGNER_FPR> --clearsign < msg.md",
    "     gpg --local-user <SIGNER_FPR> --armor --detach-sign < file",
    "",
    "  4. Verify Signature (Inline & Detached):",
    "     gpg --verify signed_message.asc",
    "     gpg --verify document.sig document.pdf",
    "",
    "=== KEY MANAGEMENT CLI COMMANDS ===",
    "",
    "  5. List / Create / Import / Batch Export Keys:",
    "     gpg --list-keys --fingerprint",
    "     gpg --list-secret-keys --fingerprint",
    "     gpg --batch --status-fd 3 --gen-key < params.txt",
    "     gpg --import keyfile.asc",
    "     gpg --armor --output keys.asc --export <FPR1> [<FPR2> ...]",
    "",
    "  6. Update Key Info / Owner Trust / Sign / Delete / Revoke:",
    "     gpg --quick-add-uid <FPR> \"Name (Note) <email>\"",
    "     gpg --quick-set-primary-uid <FPR> \"Name <email>\"",
    "     gpg --quick-revoke-uid <FPR> \"Old <email>\"",
    "     gpg --quick-set-expire <FPR> 2y ['*']",
    "     gpg --quick-add-key <FPR> rsa3072 encr 1y",
    "     printf \"<FPR1>:5:\\n\" | gpg --import-ownertrust",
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
    "1: Shortcuts",
    "2: Key Mgmt",
    "3: Editor & Crypto",
    "4: GPG CLI"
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

        case GT_HELP_TOPIC_EDITOR_CRYPTO:
            if (out_line_count) {
                *out_line_count = (int)(sizeof(s_help_editor_crypto) / sizeof(s_help_editor_crypto[0]));
            }
            return s_help_editor_crypto;

        case GT_HELP_TOPIC_CLI_GUIDE:
            if (out_line_count) {
                *out_line_count = (int)(sizeof(s_help_cli_guide) / sizeof(s_help_cli_guide[0]));
            }
            return s_help_cli_guide;

        default:
            return NULL;
    }
}

void gt_help_show(gt_help_topic_t initial_topic)
{
    gt_help_topic_t cur_topic = initial_topic;
    if (cur_topic < 0 || cur_topic >= GT_HELP_TOPIC_COUNT) {
        cur_topic = GT_HELP_TOPIC_SHORTCUTS;
    }

    int scroll = 0;
    bool open = true;
    curs_set(0);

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

        ui_draw_framed_box(win_y, win_x, win_h, win_w,
                           " gt Built-in Help & GPG Reference ", true);

        /* Render Topic Tabs on row win_y + 1 and track column bounds for mouse clicks */
        int tab_x_start[GT_HELP_TOPIC_COUNT];
        int tab_x_end[GT_HELP_TOPIC_COUNT];
        int cur_x = win_x + 2;
        move(win_y + 1, cur_x);
        for (int t = 0; t < GT_HELP_TOPIC_COUNT; t++) {
            const char *ttitle = gt_help_get_topic_title((gt_help_topic_t)t);
            tab_x_start[t] = cur_x;
            if ((gt_help_topic_t)t == cur_topic) {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
                printw(" [%s] ", ttitle);
                cur_x += (int)strlen(ttitle) + 4;
            } else {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
                printw(" %s ", ttitle);
                cur_x += (int)strlen(ttitle) + 2;
            }
            tab_x_end[t] = cur_x;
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
                 "1-4/Tab/Left/Right: Topic | Up/Dn/PgUp/PgDn: Scroll (%d/%d) | Esc: Close",
                 (total_lines > 0) ? (scroll + 1) : 0, total_lines);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));

        refresh();

        int ch = getch();
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 1) {
                    for (int t = 0; t < GT_HELP_TOPIC_COUNT; t++) {
                        if (mev.x >= tab_x_start[t] && mev.x < tab_x_end[t]) {
                            cur_topic = (gt_help_topic_t)t;
                            scroll = 0;
                            break;
                        }
                    }
                } else if (mev.y == footer_y) {
                    open = false;
                }
            }
            continue;
        }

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
                cur_topic = GT_HELP_TOPIC_EDITOR_CRYPTO;
                scroll = 0;
                break;
            case '4':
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

    curs_set(0);
    ui_draw_framed_box(win_y, win_x, win_h, win_w, " About gt ", true);

    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvprintw(win_y + 2, win_x + 4, "%s - %s", GT_PROJECT_NAME, GT_PROJECT_DESC);

    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    mvprintw(win_y + 3, win_x + 4, "Version : %s", GT_VERSION_STRING);
    mvprintw(win_y + 4, win_x + 4, "Built   : %s %s", GT_BUILD_DATE, GT_BUILD_TIME);
    mvprintw(win_y + 5, win_x + 4, "Author  : Anders Sikvall");
    mvaddstr(win_y + 7, win_x + 4, "UTF-8 ncursesw TUI with Markdown-aware editor for");
    mvaddstr(win_y + 8, win_x + 4, "GnuPG key management, crypto & live CLI learning.");
    mvaddstr(win_y + 9, win_x + 4, "Manual  : man 1 gt   |   Help : F1 / Ctrl+G");

    attrset(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
    mvaddstr(win_y + 11, win_x + (win_w - 10) / 2, " [  OK  ] ");
    attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));

    refresh();
    getch();
    ui_status_set(UI_STATUS_INFO, "%s version %s.", GT_PROJECT_NAME, GT_VERSION_STRING);
}
