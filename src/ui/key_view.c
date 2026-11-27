/**
 * @file key_view.c
 * @brief Implementation of key manager table view and operation modals.
 *
 * Implements the Borland Turbo Vision key listing view, detail inspector,
 * and dialog prompts for creation, import, export, trust, signing, deletion,
 * revocation, and educational CLI command viewing.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/key_view.h"
#include "ui/colors.h"
#include "ui/status.h"
#include "ui/file_dialog.h"
#include "model/key.h"
#include "gpg/gpg_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <curses.h>

static gt_keyring_t s_keyring;
static bool s_is_open = false;
static bool s_secret_only = false;
static int s_selected_idx = 0;
static int s_scroll_offset = 0;
static char s_last_cmd[1024] = "gpg --list-keys";

void gt_key_view_refresh(void)
{
    gt_keyring_free(&s_keyring);
    gt_keyring_init(&s_keyring);
    gt_ops_list_keys(&s_keyring, s_secret_only, NULL, s_last_cmd, sizeof(s_last_cmd));

    if (s_selected_idx >= s_keyring.count) {
        s_selected_idx = (s_keyring.count > 0) ? s_keyring.count - 1 : 0;
    }
}

bool gt_key_view_is_open(void)
{
    return s_is_open;
}

void gt_key_view_open(bool secret_only)
{
    s_is_open = true;
    s_secret_only = secret_only;
    s_selected_idx = 0;
    s_scroll_offset = 0;
    gt_key_view_refresh();
    ui_status_set(UI_STATUS_INFO, "Viewing %s keys (%d keys loaded).",
                  s_secret_only ? "secret" : "public", s_keyring.count);
}

void gt_key_view_close(void)
{
    s_is_open = false;
    ui_status_set(UI_STATUS_INFO, "Ready.");
}

/**
 * @brief Retrieve pointer to key at given index in linked list.
 */
static gt_key_t *get_key_at(int index)
{
    if (index < 0 || index >= s_keyring.count) return NULL;
    gt_key_t *k = s_keyring.head;
    for (int i = 0; k && i < index; i++) {
        k = k->next;
    }
    return k;
}

/**
 * @brief Helper to format unix epoch timestamp as YYYY-MM-DD.
 */
static void format_date(time_t t, char *buf, size_t cap)
{
    if (t == 0) {
        snprintf(buf, cap, "Never");
        return;
    }
    struct tm *tm_info = localtime(&t);
    if (!tm_info) {
        snprintf(buf, cap, "Unknown");
        return;
    }
    strftime(buf, cap, "%Y-%m-%d", tm_info);
}

void gt_key_view_render(const ui_layout_t *layout)
{
    if (!s_is_open || !layout || layout->client_height <= 0) {
        return;
    }

    int view_top = layout->client_top;
    int view_h = layout->client_height;
    int view_w = layout->cols;

    /* Draw full-width window background in white/gray */
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < view_h; y++) {
        move(view_top + y, 0);
        for (int x = 0; x < view_w; x++) {
            addch(' ');
        }
    }

    /* Window Header */
    move(view_top, 0);
    attron(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR) | A_BOLD);
    for (int x = 0; x < view_w; x++) addch(' ');
    char hdr_buf[128];
    snprintf(hdr_buf, sizeof(hdr_buf), " GPG Key Manager - [%s Keys] (%d total) ",
             s_secret_only ? "Secret / Private" : "Public", s_keyring.count);
    mvaddstr(view_top, 2, hdr_buf);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENUBAR) | A_BOLD);

    /* Table Column Headers */
    int tbl_header_y = view_top + 1;
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW) | A_BOLD | A_UNDERLINE);
    mvprintw(tbl_header_y, 1, "%-5s %-16s %-32s %-10s %-10s %-9s",
             "Type", "Key ID", "User ID / Name", "Created", "Expires", "Trust");
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW) | A_BOLD | A_UNDERLINE);

    int list_y_start = view_top + 2;
    int list_visible_rows = view_h - 7;
    if (list_visible_rows < 3) list_visible_rows = 3;

    /* Render key list rows */
    for (int i = 0; i < list_visible_rows; i++) {
        int key_idx = s_scroll_offset + i;
        int row_y = list_y_start + i;
        move(row_y, 0);

        if (key_idx < s_keyring.count) {
            gt_key_t *k = get_key_at(key_idx);
            bool is_sel = (key_idx == s_selected_idx);

            if (is_sel) {
                attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
            } else {
                attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            }

            for (int x = 0; x < view_w; x++) addch(' ');
            move(row_y, 1);

            char created_str[16], expires_str[16];
            format_date(k->created_time, created_str, sizeof(created_str));
            format_date(k->expires_time, expires_str, sizeof(expires_str));

            const char *uid_text = (k->uids && k->uids->uid_string[0]) ? k->uids->uid_string : "<No User ID>";
            const char *type_tag = (k->key_type == GT_KEY_TYPE_SECRET) ? "sec" : "pub";

            printw("%-5s %-16s %-32.32s %-10s %-10s %-9s",
                   type_tag,
                   k->key_id[0] ? k->key_id : "N/A",
                   uid_text,
                   created_str,
                   expires_str,
                   gt_trust_to_string(k->ownertrust));

            if (is_sel) {
                attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
            } else {
                attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            }
        }
    }

    /* Selected Key Details Pane */
    int detail_y = list_y_start + list_visible_rows + 1;
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    /* Divider line */
    move(detail_y - 1, 0);
    for (int x = 0; x < view_w; x++) addch(ACS_HLINE);

    gt_key_t *sel_key = get_key_at(s_selected_idx);
    if (sel_key) {
        mvprintw(detail_y, 2, "Fingerprint: %s", sel_key->fingerprint[0] ? sel_key->fingerprint : "N/A");
        mvprintw(detail_y + 1, 2, "Algorithm: %s (%d bits) | Capabilities: [%s%s%s%s]",
                 sel_key->algo_name, sel_key->key_length,
                 sel_key->can_encrypt ? "E" : "",
                 sel_key->can_sign ? "S" : "",
                 sel_key->can_certify ? "C" : "",
                 sel_key->can_authenticate ? "A" : "");

        /* Subkey info */
        if (sel_key->subkeys) {
            gt_subkey_t *sub = sel_key->subkeys;
            mvprintw(detail_y + 2, 2, "Subkey: %s %d bits [%s%s%s] ID: %s",
                     sub->algo_name, sub->key_length,
                     sub->can_encrypt ? "E" : "",
                     sub->can_sign ? "S" : "",
                     sub->can_authenticate ? "A" : "",
                     sub->key_id);
        } else {
            mvprintw(detail_y + 2, 2, "Subkeys: None");
        }
    } else {
        mvprintw(detail_y, 2, "No keys available in keyring.");
    }

    /* Action bar hotkeys (placed on client_bottom, directly above global GPG $ bar) */
    int action_y = view_top + view_h - 1;
    move(action_y, 0);
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW) | A_BOLD);
    for (int x = 0; x < view_w; x++) addch(' ');

    const char *actions = " [C]reate  [I]mport  [E]xport  [T]rust  [S]ign  [D]elete  [R]evoke  [P]review  [Esc]Close";
    mvprintw(action_y, 1, "%.*s", view_w - 2, actions);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW) | A_BOLD);

    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
}

bool gt_key_view_handle_key(int ch)
{
    if (!s_is_open) {
        return false;
    }

    switch (ch) {
        case 27: /* Esc */
            gt_key_view_close();
            return true;

        case KEY_UP:
            if (s_selected_idx > 0) {
                s_selected_idx--;
                if (s_selected_idx < s_scroll_offset) {
                    s_scroll_offset = s_selected_idx;
                }
            }
            return true;

        case KEY_DOWN:
            if (s_selected_idx + 1 < s_keyring.count) {
                s_selected_idx++;
                if (s_selected_idx >= s_scroll_offset + 10) {
                    s_scroll_offset = s_selected_idx - 9;
                }
            }
            return true;

        case 'c':
        case 'C':
            gt_key_view_action_create();
            return true;

        case 'i':
        case 'I':
            gt_key_view_action_import();
            return true;

        case 'e':
        case 'E':
            gt_key_view_action_export();
            return true;

        case 't':
        case 'T':
            gt_key_view_action_trust();
            return true;

        case 's':
        case 'S':
            gt_key_view_action_sign();
            return true;

        case 'd':
        case 'D':
            gt_key_view_action_delete();
            return true;

        case 'r':
        case 'R':
            gt_key_view_action_revoke();
            return true;

        case 'p':
        case 'P':
            gt_key_view_action_preview_cmd();
            return true;

        default:
            break;
    }

    return false;
}

void gt_key_view_action_create(void)
{
    echo();
    curs_set(1);

    int win_w = 54, win_h = 10;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < win_h; y++) {
        move(win_y + y, win_x);
        for (int x = 0; x < win_w; x++) addch(' ');
    }
    mvaddch(win_y, win_x, ACS_ULCORNER);
    for (int i = 0; i < win_w - 2; i++) addch(ACS_HLINE);
    addch(ACS_URCORNER);
    for (int y = 1; y < win_h - 1; y++) {
        mvaddch(win_y + y, win_x, ACS_VLINE);
        mvaddch(win_y + y, win_x + win_w - 1, ACS_VLINE);
    }
    mvaddch(win_y + win_h - 1, win_x, ACS_LLCORNER);
    for (int i = 0; i < win_w - 2; i++) addch(ACS_HLINE);
    addch(ACS_LRCORNER);

    mvaddstr(win_y + 1, win_x + 2, "Create New GPG Keypair");
    mvaddstr(win_y + 3, win_x + 2, "Real Name: ");
    mvaddstr(win_y + 4, win_x + 2, "Email:     ");
    mvaddstr(win_y + 5, win_x + 2, "Comment:   ");
    refresh();

    char name[128] = {0};
    char email[128] = {0};
    char comment[128] = {0};

    move(win_y + 3, win_x + 13);
    getnstr(name, sizeof(name) - 1);

    move(win_y + 4, win_x + 13);
    getnstr(email, sizeof(email) - 1);

    move(win_y + 5, win_x + 13);
    getnstr(comment, sizeof(comment) - 1);

    noecho();
    curs_set(0);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    if (name[0] == '\0') {
        ui_status_set(UI_STATUS_WARN, "Key creation cancelled: Name is required.");
        return;
    }

    gt_key_gen_params_t params;
    memset(&params, 0, sizeof(params));
    params.name = name;
    params.email = email[0] ? email : NULL;
    params.comment = comment[0] ? comment : NULL;
    params.algo = "RSA";
    params.key_length = 3072;
    params.expire_date = "1y";

    ui_status_set(UI_STATUS_INFO, "Generating keypair for '%s'... Please wait.", name);
    refresh();

    char err_buf[512] = {0};
    bool ok = gt_ops_create_key(&params, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Created key for '%s'.", name);
        gt_key_view_refresh();
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key creation failed: %.*s", 60, err_buf);
    }
}

void gt_key_view_action_import(void)
{
    char *path = gt_file_dialog_show(GT_FILE_DIALOG_OPEN, "Import Key File", "*.asc", NULL);
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Key import cancelled.");
        return;
    }

    char err_buf[512] = {0};
    bool ok = gt_ops_import_key(path, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Successfully imported key: %s", path);
        gt_key_view_refresh();
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key import failed: %.*s", 60, err_buf);
    }

    free(path);
}

void gt_key_view_action_export(void)
{
    gt_key_t *key = get_key_at(s_selected_idx);
    if (!key) {
        ui_status_set(UI_STATUS_WARN, "No key selected for export.");
        return;
    }

    char default_filename[128];
    snprintf(default_filename, sizeof(default_filename), "%s.asc",
             key->key_id[0] ? key->key_id : "key");

    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE, "Export Key File", "*.asc", default_filename);
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Key export cancelled.");
        return;
    }

    char err_buf[512] = {0};
    const char *target = key->fingerprint[0] ? key->fingerprint : key->key_id;
    bool is_sec = (key->key_type == GT_KEY_TYPE_SECRET);

    bool ok = gt_ops_export_key(target, is_sec, true, path,
                                s_last_cmd, sizeof(s_last_cmd),
                                err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Exported %s key to %s", is_sec ? "secret" : "public", path);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key export failed: %.*s", 60, err_buf);
    }

    free(path);
}

void gt_key_view_action_trust(void)
{
    gt_key_t *key = get_key_at(s_selected_idx);
    if (!key) {
        ui_status_set(UI_STATUS_WARN, "No key selected.");
        return;
    }

    int win_w = 54, win_h = 10;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < win_h; y++) {
        move(win_y + y, win_x);
        for (int x = 0; x < win_w; x++) addch(' ');
    }

    mvprintw(win_y + 1, win_x + 2, "Set Owner Trust for %s:", key->key_id);
    mvaddstr(win_y + 3, win_x + 4, "1 = Undefined");
    mvaddstr(win_y + 4, win_x + 4, "2 = Never");
    mvaddstr(win_y + 5, win_x + 4, "3 = Marginal");
    mvaddstr(win_y + 6, win_x + 4, "4 = Fully");
    mvaddstr(win_y + 7, win_x + 4, "5 = Ultimately");
    mvaddstr(win_y + 8, win_x + 2, "Press 1-5 (or Esc to cancel): ");
    refresh();

    int ch = getch();
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    if (ch >= '1' && ch <= '5') {
        gt_trust_level_t trust = gt_trust_from_code((char)ch);
        char err_buf[512] = {0};
        const char *fpr = key->fingerprint[0] ? key->fingerprint : key->key_id;
        bool ok = gt_ops_set_trust(fpr, trust, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf));
        if (ok) {
            ui_status_set(UI_STATUS_SUCCESS, "Updated trust to %s for %s", gt_trust_to_string(trust), key->key_id);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Trust update failed: %.*s", 60, err_buf);
        }
    } else {
        ui_status_set(UI_STATUS_INFO, "Trust change cancelled.");
    }
}

void gt_key_view_action_sign(void)
{
    gt_key_t *target_key = get_key_at(s_selected_idx);
    if (!target_key) {
        ui_status_set(UI_STATUS_WARN, "No key selected to sign.");
        return;
    }

    const char *target_fpr = target_key->fingerprint[0] ? target_key->fingerprint : target_key->key_id;

    ui_status_set(UI_STATUS_INFO, "Signing key %s... Please wait.", target_key->key_id);
    refresh();

    char err_buf[512] = {0};
    bool ok = gt_ops_sign_key(NULL, target_fpr, false, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Signed key %s successfully.", target_key->key_id);
        gt_key_view_refresh();
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key signing failed: %.*s", 60, err_buf);
    }
}

void gt_key_view_action_delete(void)
{
    gt_key_t *key = get_key_at(s_selected_idx);
    if (!key) {
        ui_status_set(UI_STATUS_WARN, "No key selected.");
        return;
    }

    int win_w = 54, win_h = 6;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < win_h; y++) {
        move(win_y + y, win_x);
        for (int x = 0; x < win_w; x++) addch(' ');
    }

    mvprintw(win_y + 1, win_x + 2, "Delete Key: %s?", key->key_id);
    mvaddstr(win_y + 3, win_x + 2, "Confirm deletion? [y/N]: ");
    refresh();

    int ch = getch();
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    if (ch == 'y' || ch == 'Y') {
        char err_buf[512] = {0};
        const char *fpr = key->fingerprint[0] ? key->fingerprint : key->key_id;
        bool is_sec = (key->key_type == GT_KEY_TYPE_SECRET);
        bool ok = gt_ops_delete_key(fpr, is_sec, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf));
        if (ok) {
            ui_status_set(UI_STATUS_SUCCESS, "Deleted key %s.", key->key_id);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Key deletion failed: %.*s", 60, err_buf);
        }
    } else {
        ui_status_set(UI_STATUS_INFO, "Deletion cancelled.");
    }
}

void gt_key_view_action_revoke(void)
{
    gt_key_t *key = get_key_at(s_selected_idx);
    if (!key) {
        ui_status_set(UI_STATUS_WARN, "No key selected.");
        return;
    }

    char default_name[128];
    snprintf(default_name, sizeof(default_name), "%s-revoke.asc", key->key_id);

    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE, "Generate Revocation Certificate", "*.asc", default_name);
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Revocation cancelled.");
        return;
    }

    char err_buf[512] = {0};
    const char *fpr = key->fingerprint[0] ? key->fingerprint : key->key_id;
    bool ok = gt_ops_revoke_key(fpr, path, 0, "Generated via gt",
                                s_last_cmd, sizeof(s_last_cmd),
                                err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Revocation certificate saved to %s", path);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Revocation failed: %.*s", 60, err_buf);
    }

    free(path);
}

void gt_key_view_action_preview_cmd(void)
{
    int win_w = (COLS > 76) ? 74 : (COLS - 2);
    int win_h = 10;
    if (win_w < 20 || LINES < win_h + 2) {
        return;
    }

    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < win_h; y++) {
        move(win_y + y, win_x);
        for (int x = 0; x < win_w; x++) addch(' ');
    }
    mvaddch(win_y, win_x, ACS_ULCORNER);
    for (int i = 0; i < win_w - 2; i++) addch(ACS_HLINE);
    addch(ACS_URCORNER);
    for (int y = 1; y < win_h - 1; y++) {
        mvaddch(win_y + y, win_x, ACS_VLINE);
        mvaddch(win_y + y, win_x + win_w - 1, ACS_VLINE);
    }
    mvaddch(win_y + win_h - 1, win_x, ACS_LLCORNER);
    for (int i = 0; i < win_w - 2; i++) addch(ACS_HLINE);
    addch(ACS_LRCORNER);

    attron(A_BOLD);
    mvaddstr(win_y, win_x + 3, " Educational GPG Command Line Preview ");
    attroff(A_BOLD);

    const char *cmd = ui_status_get_command();
    if (!cmd || cmd[0] == '\0') {
        cmd = s_last_cmd;
    }

    /* Render command across up to 4 wrapped lines inside dark terminal box */
    int inner_w = win_w - 6;
    size_t len = strlen(cmd);
    attron(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));
    for (int row = 0; row < 4; row++) {
        move(win_y + 2 + row, win_x + 2);
        for (int c = 0; c < win_w - 4; c++) addch(' ');
        size_t offset = (size_t)row * (size_t)inner_w;
        if (offset < len) {
            mvprintw(win_y + 2 + row, win_x + 3, "%.*s", inner_w, cmd + offset);
        }
    }
    attroff(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    mvaddstr(win_y + win_h - 2, win_x + 3, "Press any key to close...");
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    refresh();

    getch();
}
