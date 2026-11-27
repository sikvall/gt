/**
 * @file key_view.c
 * @brief Implementation of Key Manager multi-selection, navigation, and modals.
 *
 * Implements Borland / Norton Commander style multi-key tagging via Insert
 * and Space, dynamic table column scaling, and dialogs for creating, importing,
 * batch exporting, updating key information (UIDs, expiry, trust, subkeys),
 * signing, batch deleting, and revoking GPG keys.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/key_view.h"
#include "ui/colors.h"
#include "ui/status.h"
#include "ui/file_dialog.h"
#include "ui/utf8_util.h"
#include "model/key.h"
#include "gpg/gpg_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <curses.h>

#define MAX_SELECTED_BATCH 64

static gt_keyring_t s_keyring;
static bool s_is_open = false;
static bool s_secret_only = false;
static int s_selected_idx = 0;
static int s_scroll_offset = 0;
static int s_visible_rows = 10;
static char s_last_cmd[1024] = "gpg --list-keys";

/**
 * @brief Draw a clean single-line border around a modal box.
 */
static void draw_modal_box(int win_y, int win_x, int win_h, int win_w, const char *title)
{
    ui_draw_framed_box(win_y, win_x, win_h, win_w, title, true);
    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
}

void gt_key_view_refresh(void)
{
    /* Preserve marked key fingerprints across reloads when keys still exist */
    char saved_marks[MAX_SELECTED_BATCH][GT_KEY_MAX_FPR_LEN];
    int saved_count = 0;

    for (const gt_key_t *k = s_keyring.head; k && saved_count < MAX_SELECTED_BATCH; k = k->next) {
        if (k->is_selected && k->fingerprint[0] != '\0') {
            snprintf(saved_marks[saved_count++], GT_KEY_MAX_FPR_LEN, "%s", k->fingerprint);
        }
    }

    gt_keyring_free(&s_keyring);
    gt_keyring_init(&s_keyring);
    gt_ops_list_keys(&s_keyring, s_secret_only, NULL, s_last_cmd, sizeof(s_last_cmd));

    /* Restore selection marks on matching keys */
    for (int i = 0; i < saved_count; i++) {
        gt_key_t *found = gt_keyring_find(&s_keyring, saved_marks[i]);
        if (found) {
            found->is_selected = true;
        }
    }

    if (s_selected_idx >= s_keyring.count) {
        s_selected_idx = (s_keyring.count > 0) ? (s_keyring.count - 1) : 0;
    }
    if (s_scroll_offset > s_selected_idx) {
        s_scroll_offset = s_selected_idx;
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
    gt_keyring_free(&s_keyring);
    gt_keyring_init(&s_keyring);
    gt_key_view_refresh();
    ui_status_set(UI_STATUS_INFO,
                  "Viewing %s keys (%d loaded). Use Up/Down, Ins/Space to select.",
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
 * @brief Collect all explicitly selected keys, falling back to cursor key if none marked.
 *
 * @param[out] out_keys Array receiving key pointers.
 * @param[in] max_keys Capacity of out_keys.
 * @param[out] out_from_marks True if keys came from Ins/Space marks, false if cursor fallback.
 * @return Number of target keys collected.
 */
static int collect_target_keys(gt_key_t **out_keys, int max_keys, bool *out_from_marks)
{
    if (out_from_marks) *out_from_marks = false;
    if (!out_keys || max_keys <= 0) return 0;

    int marked = gt_keyring_selected_count(&s_keyring);
    if (marked > 0) {
        if (out_from_marks) *out_from_marks = true;
        int n = 0;
        for (gt_key_t *k = s_keyring.head; k && n < max_keys; k = k->next) {
            if (k->is_selected) {
                out_keys[n++] = k;
            }
        }
        return n;
    }

    gt_key_t *cur = get_key_at(s_selected_idx);
    if (cur) {
        out_keys[0] = cur;
        return 1;
    }
    return 0;
}

/**
 * @brief Ensure cursor index stays inside the visible scroll window.
 */
static void clamp_scroll(void)
{
    if (s_selected_idx < 0) {
        s_selected_idx = 0;
    }
    if (s_keyring.count > 0 && s_selected_idx >= s_keyring.count) {
        s_selected_idx = s_keyring.count - 1;
    }
    if (s_selected_idx < s_scroll_offset) {
        s_scroll_offset = s_selected_idx;
    }
    if (s_visible_rows > 0 && s_selected_idx >= s_scroll_offset + s_visible_rows) {
        s_scroll_offset = s_selected_idx - s_visible_rows + 1;
    }
    if (s_scroll_offset < 0) {
        s_scroll_offset = 0;
    }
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

    /* Window Header with UEI-tema active amber border rule & chalk-white title */
    int marked_cnt = gt_keyring_selected_count(&s_keyring);
    attron(COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD);
    mvhline(view_top, 0, ACS_HLINE, view_w);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD);

    char hdr_buf[160];
    snprintf(hdr_buf, sizeof(hdr_buf),
             " GPG Key Manager - [%s Keys] (%d total, %d selected) ",
             s_secret_only ? "Secret / Private" : "Public",
             s_keyring.count, marked_cnt);
    attron(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvprintw(view_top, 2, "%.*s", view_w - 4, hdr_buf);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);

    /* Compute responsive UID column width (baseline 80 cols -> 22 chars; wider -> expands) */
    int uid_w = view_w - 58;
    if (uid_w < 10) uid_w = 10;
    if (uid_w > 64) uid_w = 64;

    /* Table Column Headers in crisp chalk-white */
    int tbl_header_y = view_top + 1;
    attron(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD | A_UNDERLINE);
    mvprintw(tbl_header_y, 1, "%-3s %-4s %-16s %-*.*s %-10s %-10s %-8s",
             "Sel", "Type", "Key ID", uid_w, uid_w, "User ID / Name",
             "Created", "Expires", "Trust");
    attroff(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD | A_UNDERLINE);

    int list_y_start = view_top + 2;
    int list_visible_rows = view_h - 7;
    if (list_visible_rows < 3) list_visible_rows = 3;
    s_visible_rows = list_visible_rows;
    clamp_scroll();

    /* Render key list rows */
    for (int i = 0; i < list_visible_rows; i++) {
        int key_idx = s_scroll_offset + i;
        int row_y = list_y_start + i;
        move(row_y, 0);

        if (key_idx < s_keyring.count) {
            gt_key_t *k = get_key_at(key_idx);
            bool is_cur = (key_idx == s_selected_idx);
            int pair_attr = COLOR_PAIR(UI_COLOR_PAIR_WINDOW);

            if (is_cur && k->is_selected) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD;
            } else if (is_cur) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD;
            } else if (k->is_selected) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_KEY_TAGGED) | A_BOLD;
            }

            attron(pair_attr);
            for (int x = 0; x < view_w; x++) addch(' ');
            move(row_y, 1);

            char created_str[16], expires_str[16];
            format_date(k->created_time, created_str, sizeof(created_str));
            format_date(k->expires_time, expires_str, sizeof(expires_str));

            const char *uid_text = (k->uids && k->uids->uid_string[0]) ? k->uids->uid_string : "<No User ID>";
            const char *type_tag = (k->key_type == GT_KEY_TYPE_SECRET) ? "sec" : "pub";
            const char *sel_tag  = k->is_selected ? "[*]" : "[ ]";

            /*
             * Format UID using UTF-8 display-column width (not byte count!) so
             * wide/multi-byte characters like 'Täpp' never skew subsequent columns.
             */
            char uid_col[256];
            gt_utf8_format_col(uid_text, uid_w, true, uid_col, sizeof(uid_col));

            printw("%-3s %-4s %-16s %s %-10s %-10s %-8s",
                   sel_tag,
                   type_tag,
                   k->key_id[0] ? k->key_id : "N/A",
                   uid_col,
                   created_str,
                   expires_str,
                   gt_trust_to_string(k->ownertrust));

            attroff(pair_attr);
        }
    }

    /* Selected Key Details Pane framed with UEI forest-green divider */
    int detail_y = list_y_start + list_visible_rows + 1;
    attron(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
    mvhline(detail_y - 1, 0, ACS_HLINE, view_w);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
    attron(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvaddstr(detail_y - 1, 2, " Key Inspector ");
    attroff(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);

    attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    gt_key_t *sel_key = get_key_at(s_selected_idx);
    if (sel_key) {
        int uid_cnt = 0;
        for (const gt_uid_t *u = sel_key->uids; u; u = u->next) uid_cnt++;
        int sub_cnt = 0;
        for (const gt_subkey_t *s = sel_key->subkeys; s; s = s->next) sub_cnt++;

        mvprintw(detail_y, 2, "Fingerprint: %s  (UIDs: %d)",
                 sel_key->fingerprint[0] ? sel_key->fingerprint : "N/A", uid_cnt);
        mvprintw(detail_y + 1, 2, "Algorithm: %s (%d bits) | Capabilities: [%s%s%s%s]",
                 sel_key->algo_name, sel_key->key_length,
                 sel_key->can_encrypt ? "E" : "",
                 sel_key->can_sign ? "S" : "",
                 sel_key->can_certify ? "C" : "",
                 sel_key->can_authenticate ? "A" : "");

        if (sel_key->subkeys) {
            gt_subkey_t *sub = sel_key->subkeys;
            char sub_exp[16];
            format_date(sub->expires_time, sub_exp, sizeof(sub_exp));
            mvprintw(detail_y + 2, 2, "Subkeys (%d): %s %d bits [%s%s%s] ID:%s Exp:%s",
                     sub_cnt, sub->algo_name, sub->key_length,
                     sub->can_encrypt ? "E" : "",
                     sub->can_sign ? "S" : "",
                     sub->can_authenticate ? "A" : "",
                     sub->key_id, sub_exp);
        } else {
            mvprintw(detail_y + 2, 2, "Subkeys: None");
        }
    } else {
        mvprintw(detail_y, 2, "No keys in keyring. Press [C] to create or [I] to import a key.");
    }

    /* Action bar hotkeys in UEI forest-green badge style */
    int action_y = view_top + view_h - 1;
    move(action_y, 0);
    attron(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
    for (int x = 0; x < view_w; x++) addch(' ');

    const char *actions = " [Ins/Spc]Sel [U]pdate [E]xport [D]el [C]reate [I]mport [T]rust [S]ign [R]evoke";
    mvprintw(action_y, 0, "%.*s", view_w - 1, actions);
    attroff(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);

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
        case 'k':
            if (s_selected_idx > 0) {
                s_selected_idx--;
                clamp_scroll();
            }
            return true;

        case KEY_DOWN:
        case 'j':
            if (s_selected_idx + 1 < s_keyring.count) {
                s_selected_idx++;
                clamp_scroll();
            }
            return true;

        case KEY_PPAGE:
            s_selected_idx -= s_visible_rows;
            clamp_scroll();
            return true;

        case KEY_NPAGE:
            s_selected_idx += s_visible_rows;
            clamp_scroll();
            return true;

        case KEY_HOME:
            s_selected_idx = 0;
            clamp_scroll();
            return true;

        case KEY_END:
            if (s_keyring.count > 0) {
                s_selected_idx = s_keyring.count - 1;
                clamp_scroll();
            }
            return true;

        case KEY_IC: {
            /* Insert key: toggle selection on current row and advance cursor down */
            gt_key_t *cur = get_key_at(s_selected_idx);
            if (cur) {
                cur->is_selected = !cur->is_selected;
                if (s_selected_idx + 1 < s_keyring.count) {
                    s_selected_idx++;
                    clamp_scroll();
                }
                ui_status_set(UI_STATUS_INFO, "Selected %d of %d key(s).",
                              gt_keyring_selected_count(&s_keyring), s_keyring.count);
            }
            return true;
        }

        case ' ': {
            /* Spacebar: toggle selection on current row */
            gt_key_t *cur = get_key_at(s_selected_idx);
            if (cur) {
                cur->is_selected = !cur->is_selected;
                ui_status_set(UI_STATUS_INFO, "Selected %d of %d key(s).",
                              gt_keyring_selected_count(&s_keyring), s_keyring.count);
            }
            return true;
        }

        case '+':
            gt_keyring_set_all_selected(&s_keyring, true);
            ui_status_set(UI_STATUS_INFO, "Selected all %d key(s).", s_keyring.count);
            return true;

        case '-':
            gt_keyring_set_all_selected(&s_keyring, false);
            ui_status_set(UI_STATUS_INFO, "Cleared key selection.");
            return true;

        case '*':
            gt_keyring_invert_selection(&s_keyring);
            ui_status_set(UI_STATUS_INFO, "Inverted selection (%d of %d selected).",
                          gt_keyring_selected_count(&s_keyring), s_keyring.count);
            return true;

        case 'u':
        case 'U':
        case '\n':
        case KEY_ENTER:
            gt_key_view_action_update();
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
        case KEY_DC:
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
    int win_w = 56, win_h = 10;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    draw_modal_box(win_y, win_x, win_h, win_w, " Create New GPG Keypair ");

    mvaddstr(win_y + 2, win_x + 2, "Real Name: ");
    mvaddstr(win_y + 3, win_x + 2, "Email:     ");
    mvaddstr(win_y + 4, win_x + 2, "Comment:   ");
    mvaddstr(win_y + 5, win_x + 2, "Expires:   (default 1y, or 0/2y/YYYY-MM-DD)");
    mvaddstr(win_y + 6, win_x + 2, "           ");
    refresh();

    echo();
    curs_set(1);

    char name[128] = {0};
    char email[128] = {0};
    char comment[128] = {0};
    char expire[32] = {0};

    move(win_y + 2, win_x + 13);
    getnstr(name, sizeof(name) - 1);

    move(win_y + 3, win_x + 13);
    getnstr(email, sizeof(email) - 1);

    move(win_y + 4, win_x + 13);
    getnstr(comment, sizeof(comment) - 1);

    move(win_y + 6, win_x + 13);
    getnstr(expire, sizeof(expire) - 1);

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
    params.expire_date = expire[0] ? expire : "1y";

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
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No key(s) available to export.");
        return;
    }

    char default_filename[128];
    char dlg_title[80];
    if (count == 1) {
        snprintf(default_filename, sizeof(default_filename), "%s.asc",
                 targets[0]->key_id[0] ? targets[0]->key_id : "key");
        snprintf(dlg_title, sizeof(dlg_title), "Export %s Key",
                 s_secret_only ? "Secret" : "Public");
    } else {
        snprintf(default_filename, sizeof(default_filename), "%s",
                 s_secret_only ? "selected-secret-keys.asc" : "selected-keys.asc");
        snprintf(dlg_title, sizeof(dlg_title), "Export %d Selected %s Keys",
                 count, s_secret_only ? "Secret" : "Public");
    }

    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE, dlg_title, "*.asc", default_filename);
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Key export cancelled.");
        return;
    }

    const char *fprs[MAX_SELECTED_BATCH];
    for (int i = 0; i < count; i++) {
        fprs[i] = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
    }

    char err_buf[512] = {0};
    bool ok = gt_ops_export_keys(fprs, count, s_secret_only, true, path,
                                 s_last_cmd, sizeof(s_last_cmd),
                                 err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Exported %d %s key(s) to %s",
                      count, s_secret_only ? "secret" : "public", path);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key export failed: %.*s", 60, err_buf);
    }

    free(path);
}

void gt_key_view_action_trust(void)
{
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No key selected.");
        return;
    }

    int win_w = 56, win_h = 11;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    draw_modal_box(win_y, win_x, win_h, win_w, " Set Owner Trust ");
    if (count == 1) {
        mvprintw(win_y + 1, win_x + 2, "Target Key: %s", targets[0]->key_id);
    } else {
        mvprintw(win_y + 1, win_x + 2, "Target: %d selected keys", count);
    }
    mvaddstr(win_y + 3, win_x + 4, "1 = Undefined");
    mvaddstr(win_y + 4, win_x + 4, "2 = Never");
    mvaddstr(win_y + 5, win_x + 4, "3 = Marginal");
    mvaddstr(win_y + 6, win_x + 4, "4 = Fully");
    mvaddstr(win_y + 7, win_x + 4, "5 = Ultimately");
    mvaddstr(win_y + 9, win_x + 2, "Press 1-5 (or Esc to cancel): ");
    refresh();

    int ch = getch();
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    if (ch >= '1' && ch <= '5') {
        gt_trust_level_t trust = gt_trust_from_code((char)ch);
        const char *fprs[MAX_SELECTED_BATCH];
        for (int i = 0; i < count; i++) {
            fprs[i] = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
        }

        char err_buf[512] = {0};
        bool ok = gt_ops_set_trust_batch(fprs, count, trust,
                                         s_last_cmd, sizeof(s_last_cmd),
                                         err_buf, sizeof(err_buf));
        if (ok) {
            ui_status_set(UI_STATUS_SUCCESS, "Set owner trust to %s on %d key(s).",
                          gt_trust_to_string(trust), count);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Trust update failed: %.*s", 60, err_buf);
        }
    } else {
        ui_status_set(UI_STATUS_INFO, "Trust change cancelled.");
    }
}

void gt_key_view_action_update(void)
{
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No key selected to update.");
        return;
    }

    gt_key_t *primary = targets[0];
    const char *primary_fpr = primary->fingerprint[0] ? primary->fingerprint : primary->key_id;

    int win_w = 64, win_h = 14;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    draw_modal_box(win_y, win_x, win_h, win_w, " Update Key Information ");

    if (count == 1) {
        const char *uid_txt = (primary->uids && primary->uids->uid_string[0])
                              ? primary->uids->uid_string : "<No UID>";
        char uid_disp[256];
        gt_utf8_format_col(uid_txt, win_w - 26, false, uid_disp, sizeof(uid_disp));
        mvprintw(win_y + 1, win_x + 2, "Key: %s  (%s)",
                 primary->key_id, uid_disp);
    } else {
        mvprintw(win_y + 1, win_x + 2, "Batch Selection: %d keys marked", count);
    }

    mvaddstr(win_y + 3, win_x + 3, "1 = Add / Update User ID (Name, Email, Comment)");
    mvaddstr(win_y + 4, win_x + 3, "2 = Revoke a Secondary User ID");
    mvaddstr(win_y + 5, win_x + 3, "3 = Change Expiration Date (Primary & Subkeys) [Batch OK]");
    mvaddstr(win_y + 6, win_x + 3, "4 = Change Owner Trust Level (1..5)            [Batch OK]");
    mvaddstr(win_y + 7, win_x + 3, "5 = Add New Subkey (Encrypt / Sign / Auth)");
    mvaddstr(win_y + 9, win_x + 3, "(Note: Options 1, 2, 3, 5 require owning the secret key)");
    mvaddstr(win_y + 11, win_x + 2, "Select option 1-5 (or Esc to cancel): ");
    refresh();

    int choice = getch();
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    if (choice == 27) {
        ui_status_set(UI_STATUS_INFO, "Key update cancelled.");
        return;
    }

    /* Option 4 delegates directly to the batch-capable trust dialog */
    if (choice == '4') {
        gt_key_view_action_trust();
        return;
    }

    /* Option 1: Add / Update User ID */
    if (choice == '1') {
        draw_modal_box(win_y, win_x, 12, win_w, " Add / Update User ID ");
        mvprintw(win_y + 1, win_x + 2, "Updating Key: %s", primary->key_id);
        mvaddstr(win_y + 3, win_x + 2, "New Name:     ");
        mvaddstr(win_y + 4, win_x + 2, "New Email:    ");
        mvaddstr(win_y + 5, win_x + 2, "New Comment:  ");
        mvaddstr(win_y + 6, win_x + 2, "Set Primary?  [Y/n]: ");
        mvaddstr(win_y + 7, win_x + 2, "Passphrase:   (leave blank if unprotected)");
        mvaddstr(win_y + 8, win_x + 2, "              ");
        refresh();

        echo();
        curs_set(1);
        char name[128] = {0}, email[128] = {0}, comment[128] = {0};
        char prim_ans[8] = {0}, pass[128] = {0};

        move(win_y + 3, win_x + 16); getnstr(name, sizeof(name) - 1);
        move(win_y + 4, win_x + 16); getnstr(email, sizeof(email) - 1);
        move(win_y + 5, win_x + 16); getnstr(comment, sizeof(comment) - 1);
        move(win_y + 6, win_x + 23); getnstr(prim_ans, sizeof(prim_ans) - 1);
        noecho();
        move(win_y + 8, win_x + 16); getnstr(pass, sizeof(pass) - 1);
        curs_set(0);
        attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

        if (name[0] == '\0') {
            ui_status_set(UI_STATUS_WARN, "Add UID cancelled: Name cannot be empty.");
            return;
        }

        bool make_primary = (prim_ans[0] != 'n' && prim_ans[0] != 'N');
        char err_buf[512] = {0};
        bool ok = gt_ops_add_uid(primary_fpr, name, email, comment,
                                 make_primary, pass,
                                 s_last_cmd, sizeof(s_last_cmd),
                                 err_buf, sizeof(err_buf));
        memset(pass, 0, sizeof(pass));

        if (ok) {
            ui_status_set(UI_STATUS_SUCCESS, "Updated User ID on key %s.", primary->key_id);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Update UID failed: %.*s", 60, err_buf);
        }
        return;
    }

    /* Option 2: Revoke Secondary User ID */
    if (choice == '2') {
        int uid_count = 0;
        const gt_uid_t *uid_arr[16];
        for (const gt_uid_t *u = primary->uids; u && uid_count < 16; u = u->next) {
            uid_arr[uid_count++] = u;
        }

        if (uid_count < 2) {
            ui_status_set(UI_STATUS_WARN, "Key %s only has %d UID (cannot revoke sole UID).",
                          primary->key_id, uid_count);
            return;
        }

        draw_modal_box(win_y, win_x, 13, win_w, " Revoke User ID ");
        mvprintw(win_y + 1, win_x + 2, "Select UID on %s to revoke:", primary->key_id);
        int max_show = (uid_count > 6) ? 6 : uid_count;
        for (int i = 0; i < max_show; i++) {
            char u_disp[256];
            gt_utf8_format_col(uid_arr[i]->uid_string, win_w - 10, false, u_disp, sizeof(u_disp));
            mvprintw(win_y + 3 + i, win_x + 3, "%d = %s", i + 1, u_disp);
        }
        mvprintw(win_y + 10, win_x + 2, "Press 1-%d (or Esc to cancel): ", max_show);
        refresh();

        int uch = getch();
        attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

        int uid_idx = uch - '1';
        if (uid_idx >= 0 && uid_idx < max_show) {
            char err_buf[512] = {0};
            bool ok = gt_ops_revoke_uid(primary_fpr, uid_arr[uid_idx]->uid_string, "",
                                        s_last_cmd, sizeof(s_last_cmd),
                                        err_buf, sizeof(err_buf));
            if (ok) {
                ui_status_set(UI_STATUS_SUCCESS, "Revoked UID '%s'.", uid_arr[uid_idx]->uid_string);
                gt_key_view_refresh();
            } else {
                ui_status_set(UI_STATUS_ERROR, "Revoke UID failed: %.*s", 60, err_buf);
            }
        } else {
            ui_status_set(UI_STATUS_INFO, "UID revocation cancelled.");
        }
        return;
    }

    /* Option 3: Change Expiration Date (supports batch selected keys!) */
    if (choice == '3') {
        draw_modal_box(win_y, win_x, 11, win_w, " Change Key Expiration ");
        mvprintw(win_y + 1, win_x + 2, "Updating expiration on %d key(s)", count);
        mvaddstr(win_y + 3, win_x + 2, "Examples: 0 (never), 30d, 90d, 1y, 2y, YYYY-MM-DD");
        mvaddstr(win_y + 4, win_x + 2, "New Expire:     ");
        mvaddstr(win_y + 5, win_x + 2, "Update Subkeys? [Y/n]: ");
        mvaddstr(win_y + 6, win_x + 2, "Passphrase:     (blank if unprotected)");
        mvaddstr(win_y + 7, win_x + 2, "                ");
        refresh();

        echo();
        curs_set(1);
        char exp_str[64] = {0}, sub_ans[8] = {0}, pass[128] = {0};
        move(win_y + 4, win_x + 18); getnstr(exp_str, sizeof(exp_str) - 1);
        move(win_y + 5, win_x + 25); getnstr(sub_ans, sizeof(sub_ans) - 1);
        noecho();
        move(win_y + 7, win_x + 18); getnstr(pass, sizeof(pass) - 1);
        curs_set(0);
        attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

        if (exp_str[0] == '\0') {
            memset(pass, 0, sizeof(pass));
            ui_status_set(UI_STATUS_WARN, "Expiration update cancelled.");
            return;
        }

        bool inc_subs = (sub_ans[0] != 'n' && sub_ans[0] != 'N');
        int updated = 0;
        char err_buf[512] = {0};

        for (int i = 0; i < count; i++) {
            const char *fpr = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
            if (gt_ops_set_expire(fpr, exp_str, inc_subs, pass,
                                  s_last_cmd, sizeof(s_last_cmd),
                                  err_buf, sizeof(err_buf))) {
                updated++;
            }
        }
        memset(pass, 0, sizeof(pass));

        if (updated == count) {
            ui_status_set(UI_STATUS_SUCCESS, "Updated expiration to '%s' on %d key(s).", exp_str, updated);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Updated %d/%d key(s). Last err: %.*s",
                          updated, count, 45, err_buf);
            gt_key_view_refresh();
        }
        return;
    }

    /* Option 5: Add New Subkey */
    if (choice == '5') {
        draw_modal_box(win_y, win_x, 11, win_w, " Add New Subkey ");
        mvprintw(win_y + 1, win_x + 2, "Target Key: %s", primary->key_id);
        mvaddstr(win_y + 3, win_x + 2, "Algorithm (default rsa3072): ");
        mvaddstr(win_y + 4, win_x + 2, "Usage (encr / sign / auth):  ");
        mvaddstr(win_y + 5, win_x + 2, "Expires (default 1y, or 0):  ");
        mvaddstr(win_y + 6, win_x + 2, "Passphrase (if protected):   ");
        refresh();

        echo();
        curs_set(1);
        char algo[32] = {0}, usage[32] = {0}, exp_str[32] = {0}, pass[128] = {0};
        move(win_y + 3, win_x + 31); getnstr(algo, sizeof(algo) - 1);
        move(win_y + 4, win_x + 31); getnstr(usage, sizeof(usage) - 1);
        move(win_y + 5, win_x + 31); getnstr(exp_str, sizeof(exp_str) - 1);
        noecho();
        move(win_y + 6, win_x + 31); getnstr(pass, sizeof(pass) - 1);
        curs_set(0);
        attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

        ui_status_set(UI_STATUS_INFO, "Generating new subkey on %s...", primary->key_id);
        refresh();

        char err_buf[512] = {0};
        bool ok = gt_ops_add_subkey(primary_fpr,
                                    algo[0] ? algo : "rsa3072",
                                    usage[0] ? usage : "encr",
                                    exp_str[0] ? exp_str : "1y",
                                    pass,
                                    s_last_cmd, sizeof(s_last_cmd),
                                    err_buf, sizeof(err_buf));
        memset(pass, 0, sizeof(pass));

        if (ok) {
            ui_status_set(UI_STATUS_SUCCESS, "Added new subkey to %s.", primary->key_id);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Add subkey failed: %.*s", 60, err_buf);
        }
        return;
    }

    ui_status_set(UI_STATUS_INFO, "Key update cancelled.");
}

void gt_key_view_action_sign(void)
{
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No key selected to sign.");
        return;
    }

    ui_status_set(UI_STATUS_INFO, "Signing %d key(s)... Please wait.", count);
    refresh();

    int signed_ok = 0;
    char err_buf[512] = {0};
    for (int i = 0; i < count; i++) {
        const char *target_fpr = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
        if (gt_ops_sign_key(NULL, target_fpr, false, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf))) {
            signed_ok++;
        }
    }

    if (signed_ok == count) {
        ui_status_set(UI_STATUS_SUCCESS, "Signed %d key(s) successfully.", signed_ok);
        gt_key_view_refresh();
    } else {
        ui_status_set(UI_STATUS_ERROR, "Signed %d/%d key(s). Err: %.*s", signed_ok, count, 50, err_buf);
    }
}

void gt_key_view_action_delete(void)
{
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No key selected.");
        return;
    }

    int win_w = 60, win_h = 8;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;

    draw_modal_box(win_y, win_x, win_h, win_w, " Confirm Key Deletion ");

    if (count == 1) {
        mvprintw(win_y + 2, win_x + 2, "Delete key %s?", targets[0]->key_id);
    } else {
        mvprintw(win_y + 2, win_x + 2, "Delete %d selected keys?", count);
    }

    mvprintw(win_y + 4, win_x + 2, "[y] Delete %s   [a] Delete Secret+Public   [N] Cancel",
             s_secret_only ? "Secret" : "Public");
    mvaddstr(win_y + 5, win_x + 2, "Choice: ");
    refresh();

    int ch = getch();
    attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));

    if (ch == 'y' || ch == 'Y' || ch == 'a' || ch == 'A') {
        bool delete_both = (ch == 'a' || ch == 'A');
        const char *fprs[MAX_SELECTED_BATCH];
        for (int i = 0; i < count; i++) {
            fprs[i] = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
        }

        char err_buf[512] = {0};
        bool ok = gt_ops_delete_keys(fprs, count, s_secret_only, delete_both,
                                     s_last_cmd, sizeof(s_last_cmd),
                                     err_buf, sizeof(err_buf));
        if (ok) {
            /* Clear marks on deleted items before refreshing */
            for (int i = 0; i < count; i++) {
                targets[i]->is_selected = false;
            }
            ui_status_set(UI_STATUS_SUCCESS, "Deleted %d key(s).", count);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR,
                          "Delete failed (tip: press 'a' if secret key exists): %.*s",
                          36, err_buf);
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

    draw_modal_box(win_y, win_x, win_h, win_w, " Educational GPG Command Line Preview ");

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

bool gt_key_view_handle_mouse(const ui_layout_t *layout,
                              int mouse_x, int mouse_y, mmask_t bstate)
{
    if (!s_is_open || !layout) {
        return false;
    }

    const mmask_t click_mask = BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED;
    if (!(bstate & click_mask)) {
        return false;
    }

    int view_top = layout->client_top;
    int view_h   = layout->client_height;
    int list_y_start = view_top + 2;
    int action_y = view_top + view_h - 1;

    /* 1. Click on a Key Row in the table */
    if (mouse_y >= list_y_start && mouse_y < list_y_start + s_visible_rows) {
        int clicked_idx = s_scroll_offset + (mouse_y - list_y_start);
        if (clicked_idx >= 0 && clicked_idx < s_keyring.count) {
            s_selected_idx = clicked_idx;
            gt_key_t *k = get_key_at(clicked_idx);
            /* Clicking in the '[*]' selection column (cols 0..4) toggles mark */
            if (k && mouse_x <= 4) {
                k->is_selected = !k->is_selected;
                ui_status_set(UI_STATUS_INFO, "Selected %d of %d key(s).",
                              gt_keyring_selected_count(&s_keyring), s_keyring.count);
            } else if (bstate & BUTTON1_DOUBLE_CLICKED) {
                gt_key_view_action_update();
            }
            return true;
        }
    }

    /* 2. Click on the Key Manager bottom Action Bar */
    if (mouse_y == action_y) {
        /* " [Ins/Spc]Sel [U]pdate [E]xport [D]el [C]reate [I]mport [T]rust [S]ign [R]evoke" */
        if (mouse_x >= 1 && mouse_x <= 12) {
            gt_key_t *cur = get_key_at(s_selected_idx);
            if (cur) cur->is_selected = !cur->is_selected;
        } else if (mouse_x >= 14 && mouse_x <= 21) {
            gt_key_view_action_update();
        } else if (mouse_x >= 23 && mouse_x <= 30) {
            gt_key_view_action_export();
        } else if (mouse_x >= 32 && mouse_x <= 36) {
            gt_key_view_action_delete();
        } else if (mouse_x >= 38 && mouse_x <= 45) {
            gt_key_view_action_create();
        } else if (mouse_x >= 47 && mouse_x <= 54) {
            gt_key_view_action_import();
        } else if (mouse_x >= 56 && mouse_x <= 62) {
            gt_key_view_action_trust();
        } else if (mouse_x >= 64 && mouse_x <= 69) {
            gt_key_view_action_sign();
        } else if (mouse_x >= 71 && mouse_x <= 78) {
            gt_key_view_action_revoke();
        }
        return true;
    }

    return false;
}
