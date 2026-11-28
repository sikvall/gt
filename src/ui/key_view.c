/**
 * @file key_view.c
 * @brief Implementation of Key Manager multi-selection, navigation, and modals.
 *
 * Implements Borland / UEI-tema multi-key tagging via Insert and Space,
 * dynamic UTF-8 column scaling, an interactive calendar/preset expiration
 * picker, and colon-aligned Tab/Shift+Tab form dialogs with visual input
 * fields and [ OK ] / [ Cancel ] buttons for creating, importing, exporting,
 * updating, signing, deleting, and revoking GPG keys.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/key_view.h"
#include "config.h"
#include "ui/colors.h"
#include "ui/status.h"
#include "ui/file_dialog.h"
#include "ui/utf8_util.h"
#include "model/key.h"
#include "gpg/gpg_ops.h"
#include "gpg/gpg_runner.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <curses.h>

#define MAX_SELECTED_BATCH 64

gt_key_health_t gt_key_assess_health(const gt_key_t *key, time_t now)
{
    if (!key) return GT_KEY_HEALTH_OK;
    if (key->validity == GT_TRUST_REVOKED || key->ownertrust == GT_TRUST_REVOKED) {
        return GT_KEY_HEALTH_REVOKED;
    }
    if (key->validity == GT_TRUST_EXPIRED ||
        (key->expires_time > 0 && key->expires_time <= now)) {
        return GT_KEY_HEALTH_EXPIRED;
    }
    if (key->expires_time > now && (key->expires_time - now) <= (30L * 86400L)) {
        return GT_KEY_HEALTH_EXPIRING_SOON;
    }
    return GT_KEY_HEALTH_OK;
}

const char *gt_key_health_badge(gt_key_health_t health)
{
    switch (health) {
        case GT_KEY_HEALTH_REVOKED:       return "[REV]";
        case GT_KEY_HEALTH_EXPIRED:       return "[EXP]";
        case GT_KEY_HEALTH_EXPIRING_SOON: return "[<30d]";
        case GT_KEY_HEALTH_OK:
        default:                          return "[OK]";
    }
}
#define EXPIRE_PRESET_COUNT 8
#define EXPIRE_PRESET_CUSTOM 7

static gt_keyring_t s_keyring;
static bool s_is_open = false;
static bool s_secret_only = false;
static int s_selected_idx = 0;
static int s_scroll_offset = 0;
static int s_visible_rows = 10;
static char s_last_cmd[1024] = "gpg --list-keys";

static const char *const s_expire_labels[EXPIRE_PRESET_COUNT] = {
    "30 Days",
    "90 Days",
    "6 Months",
    "1 Year (Recommended)",
    "2 Years",
    "5 Years",
    "Never Expires",
    "Custom Date (YYYY-MM-DD)"
};

/* ==========================================================================
 * UTF-8 Field Input & Expiration Calendar Helpers
 * ========================================================================== */

/**
 * @brief Append or backspace UTF-8 characters inside a single-line dialog buffer.
 *
 * @return true if @p ch modified @p buf, false otherwise.
 */
static bool edit_text_buf(char *buf, size_t cap, int ch, bool masked_ascii_only)
{
    size_t len = strlen(buf);

    if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
        if (len > 0) {
            size_t pos = len - 1;
            while (pos > 0 && (((unsigned char)buf[pos] & 0xC0) == 0x80)) {
                pos--;
            }
            buf[pos] = '\0';
        }
        return true;
    }

    if (ch >= 32 && ch <= 126) {
        if (len + 1 < cap) {
            buf[len] = (char)ch;
            buf[len + 1] = '\0';
        }
        return true;
    }

    if (!masked_ascii_only && ch >= 0xC2 && ch <= 0xF4 && ch < KEY_MIN) {
        int expected = 2;
        if ((ch & 0xF0) == 0xE0) expected = 3;
        else if ((ch & 0xF8) == 0xF0) expected = 4;

        char seq[4];
        int got = 0;
        seq[got++] = (char)(unsigned char)ch;

        nodelay(stdscr, TRUE);
        while (got < expected) {
            int nb = getch();
            if (nb == ERR) break;
            seq[got++] = (char)(unsigned char)nb;
        }
        nodelay(stdscr, FALSE);

        if (len + (size_t)got < cap) {
            memcpy(buf + len, seq, (size_t)got);
            buf[len + (size_t)got] = '\0';
        }
        return true;
    }

    return false;
}

void gt_key_compute_expire_preview(int preset_idx,
                                   char *out_spec, size_t spec_cap,
                                   char *out_date, size_t date_cap)
{
    if (out_spec && spec_cap > 0) out_spec[0] = '\0';
    if (out_date && date_cap > 0) out_date[0] = '\0';

    if (preset_idx == 6) {
        if (out_spec && spec_cap > 0) snprintf(out_spec, spec_cap, "0");
        if (out_date && date_cap > 0) snprintf(out_date, date_cap, "Never (No expiration)");
        return;
    }

    time_t now = time(NULL);
    struct tm tm_val;
    struct tm *lt = localtime(&now);
    if (!lt) {
        if (out_spec && spec_cap > 0) snprintf(out_spec, spec_cap, "1y");
        if (out_date && date_cap > 0) snprintf(out_date, date_cap, "2027-11-27");
        return;
    }
    tm_val = *lt;
    tm_val.tm_hour = 12;
    tm_val.tm_min  = 0;
    tm_val.tm_sec  = 0;
    tm_val.tm_isdst = -1;

    const char *spec = "1y";
    switch (preset_idx) {
        case 0: spec = "30d";  tm_val.tm_mday += 30;  break;
        case 1: spec = "90d";  tm_val.tm_mday += 90;  break;
        case 2: spec = "182d"; tm_val.tm_mday += 182; break;
        case 3: default: spec = "1y"; tm_val.tm_year += 1; break;
        case 4: spec = "2y";   tm_val.tm_year += 2;   break;
        case 5: spec = "5y";   tm_val.tm_year += 5;   break;
    }

    mktime(&tm_val);
    if (out_spec && spec_cap > 0) {
        snprintf(out_spec, spec_cap, "%s", spec);
    }
    if (out_date && date_cap > 0) {
        strftime(out_date, date_cap, "%Y-%m-%d", &tm_val);
    }
}

bool gt_key_validate_custom_date(const char *yyyy_mm_dd)
{
    if (!yyyy_mm_dd || strlen(yyyy_mm_dd) != 10) {
        return false;
    }
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (yyyy_mm_dd[i] != '-') return false;
        } else {
            if (!isdigit((unsigned char)yyyy_mm_dd[i])) return false;
        }
    }

    int y = atoi(yyyy_mm_dd);
    int m = atoi(yyyy_mm_dd + 5);
    int d = atoi(yyyy_mm_dd + 8);

    if (y < 2020 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) {
        return false;
    }

    /* Check exact calendar validity by normalizing via mktime and comparing fields */
    struct tm cand;
    memset(&cand, 0, sizeof(cand));
    cand.tm_year  = y - 1900;
    cand.tm_mon   = m - 1;
    cand.tm_mday  = d;
    cand.tm_hour  = 23;
    cand.tm_min   = 59;
    cand.tm_sec   = 59;
    cand.tm_isdst = -1;

    struct tm check = cand;
    time_t cand_t = mktime(&check);
    if (cand_t == (time_t)-1) {
        return false;
    }
    if (check.tm_year != cand.tm_year ||
        check.tm_mon  != cand.tm_mon  ||
        check.tm_mday != cand.tm_mday) {
        /* Caught invalid day such as Feb 30 or Apr 31 */
        return false;
    }

    /* Ensure expiration date is strictly in the future relative to today */
    time_t now = time(NULL);
    struct tm *today = localtime(&now);
    if (today) {
        int today_num = (today->tm_year + 1900) * 10000 + (today->tm_mon + 1) * 100 + today->tm_mday;
        int cand_num  = y * 10000 + m * 100 + d;
        if (cand_num <= today_num) {
            return false;
        }
    }

    return true;
}

/**
 * @brief Step a YYYY-MM-DD buffer by @p d_years, @p d_months, or @p d_days.
 */
static void step_custom_date(char *date_buf, size_t cap, int d_years, int d_months, int d_days)
{
    int y = 0, m = 0, d = 0;
    if (strlen(date_buf) == 10 && sscanf(date_buf, "%d-%d-%d", &y, &m, &d) == 3) {
        /* Parsed existing date */
    } else {
        char dummy[16];
        gt_key_compute_expire_preview(3, dummy, sizeof(dummy), date_buf, cap);
        if (sscanf(date_buf, "%d-%d-%d", &y, &m, &d) != 3) return;
    }

    struct tm tm_val;
    memset(&tm_val, 0, sizeof(tm_val));
    tm_val.tm_year  = y - 1900 + d_years;
    tm_val.tm_mon   = m - 1 + d_months;
    tm_val.tm_mday  = d + d_days;
    tm_val.tm_hour  = 12;
    tm_val.tm_isdst = -1;

    if (mktime(&tm_val) != (time_t)-1) {
        /* Clamp against falling into the past */
        time_t now = time(NULL) + 86400;
        time_t cur = mktime(&tm_val);
        if (cur < now) {
            struct tm *tom = localtime(&now);
            if (tom) tm_val = *tom;
        }
        strftime(date_buf, cap, "%Y-%m-%d", &tm_val);
    }
}

/**
 * @brief Handle keystrokes when focus is on an `Expire Date:` field.
 *
 * Supports Left/Right (-1/+1 day), [ / ] or PgDn/PgUp (-1/+1 month),
 * < / > or + (-1/+1 year), or direct YYYY-MM-DD typing, automatically
 * switching @p *preset_idx to EXPIRE_PRESET_CUSTOM.
 */
static bool handle_expire_date_key(int *preset_idx, char *custom_date, size_t date_cap, int ch)
{
    if (ch == KEY_LEFT) {
        *preset_idx = EXPIRE_PRESET_CUSTOM;
        step_custom_date(custom_date, date_cap, 0, 0, -1);
        return true;
    }
    if (ch == KEY_RIGHT) {
        *preset_idx = EXPIRE_PRESET_CUSTOM;
        step_custom_date(custom_date, date_cap, 0, 0, +1);
        return true;
    }
    if (ch == '[' || ch == KEY_NPAGE) {
        *preset_idx = EXPIRE_PRESET_CUSTOM;
        step_custom_date(custom_date, date_cap, 0, -1, 0);
        return true;
    }
    if (ch == ']' || ch == KEY_PPAGE) {
        *preset_idx = EXPIRE_PRESET_CUSTOM;
        step_custom_date(custom_date, date_cap, 0, +1, 0);
        return true;
    }
    if (ch == '<') {
        *preset_idx = EXPIRE_PRESET_CUSTOM;
        step_custom_date(custom_date, date_cap, -1, 0, 0);
        return true;
    }
    if (ch == '>' || ch == '+') {
        *preset_idx = EXPIRE_PRESET_CUSTOM;
        step_custom_date(custom_date, date_cap, +1, 0, 0);
        return true;
    }
    if (ch == KEY_BACKSPACE || ch == 127 || ch == 8 ||
        isdigit((unsigned char)ch) || ch == '-') {
        if (*preset_idx != EXPIRE_PRESET_CUSTOM) {
            if (*preset_idx == 6) {
                char dummy[16];
                gt_key_compute_expire_preview(3, dummy, sizeof(dummy), custom_date, date_cap);
            }
            *preset_idx = EXPIRE_PRESET_CUSTOM;
        }
        return edit_text_buf(custom_date, date_cap, ch, true);
    }
    return false;
}

/* ==========================================================================
 * Keyring State & Table View
 * ========================================================================== */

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

static gt_key_t *get_key_at(int index)
{
    if (index < 0 || index >= s_keyring.count) return NULL;
    gt_key_t *k = s_keyring.head;
    for (int i = 0; k && i < index; i++) {
        k = k->next;
    }
    return k;
}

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

    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    for (int y = 0; y < view_h; y++) {
        mvhline(view_top + y, 0, ' ', view_w);
    }

    /* Window Header with UEI-tema active amber border rule & chalk-white title */
    int marked_cnt = gt_keyring_selected_count(&s_keyring);
    attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD);
    mvhline(view_top, 0, ACS_HLINE, view_w);

    char hdr_buf[160];
    snprintf(hdr_buf, sizeof(hdr_buf),
             " GPG Key Manager - [%s Keys] (%d total, %d selected) ",
             s_secret_only ? "Secret / Private" : "Public",
             s_keyring.count, marked_cnt);
    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvprintw(view_top, 2, "%.*s", view_w - 4, hdr_buf);

    /* Compute responsive UID column width */
    int uid_w = view_w - 58;
    if (uid_w < 10) uid_w = 10;
    if (uid_w > 64) uid_w = 64;

    int tbl_header_y = view_top + 1;
    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD | A_UNDERLINE);
    mvprintw(tbl_header_y, 1, "%-3s %-4s %-16s %-*.*s %-10s %-10s %-8s",
             "Sel", "Type", "Key ID", uid_w, uid_w, "User ID / Name",
             "Created", "Expires", "Trust");

    int list_y_start = view_top + 2;
    int list_visible_rows = view_h - 7;
    if (list_visible_rows < 3) list_visible_rows = 3;
    s_visible_rows = list_visible_rows;
    clamp_scroll();

    time_t now_ts = time(NULL);

    /* Render key list rows */
    for (int i = 0; i < list_visible_rows; i++) {
        int key_idx = s_scroll_offset + i;
        int row_y = list_y_start + i;

        if (key_idx < s_keyring.count) {
            gt_key_t *k = get_key_at(key_idx);
            bool is_cur = (key_idx == s_selected_idx);
            gt_key_health_t health = gt_key_assess_health(k, now_ts);
            attr_t pair_attr = COLOR_PAIR(UI_COLOR_PAIR_WINDOW);

            if (is_cur && k->is_selected) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL_HK) | A_BOLD;
            } else if (is_cur) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD;
            } else if (k->is_selected) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_KEY_TAGGED) | A_BOLD;
            } else if (health == GT_KEY_HEALTH_REVOKED || health == GT_KEY_HEALTH_EXPIRED) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD;
            } else if (health == GT_KEY_HEALTH_EXPIRING_SOON) {
                pair_attr = COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD;
            }

            attrset(pair_attr);
            mvhline(row_y, 0, ' ', view_w);
            move(row_y, 1);

            char created_str[16], expires_str[16];
            format_date(k->created_time, created_str, sizeof(created_str));
            format_date(k->expires_time, expires_str, sizeof(expires_str));

            const char *uid_text = (k->uids && k->uids->uid_string[0]) ? k->uids->uid_string : "<No User ID>";
            const char *type_tag = (k->key_type == GT_KEY_TYPE_SECRET) ? "sec" : "pub";
            const char *sel_tag  = k->is_selected ? "[*]" : "[ ]";
            const char *badge    = gt_key_health_badge(health);

            int adj_uid_w = (uid_w > 12) ? (uid_w - 7) : uid_w;
            char uid_col[256];
            gt_utf8_format_col(uid_text, adj_uid_w, true, uid_col, sizeof(uid_col));

            printw("%-3s %-4s %-16s %s %-6s %-10s %-10s %-8s",
                   sel_tag,
                   type_tag,
                   k->key_id[0] ? k->key_id : "N/A",
                   uid_col,
                   badge,
                   created_str,
                   expires_str,
                   gt_trust_to_string(k->ownertrust));
        }
    }

    /* Selected Key Details Pane */
    int detail_y = list_y_start + list_visible_rows + 1;
    attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
    mvhline(detail_y - 1, 0, ACS_HLINE, view_w);
    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
    mvaddstr(detail_y - 1, 2, " Key Inspector ");

    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
    gt_key_t *sel_key = get_key_at(s_selected_idx);
    if (sel_key) {
        int uid_cnt = 0;
        for (const gt_uid_t *u = sel_key->uids; u; u = u->next) uid_cnt++;
        int sub_cnt = 0;
        for (const gt_subkey_t *s = sel_key->subkeys; s; s = s->next) sub_cnt++;
        gt_key_health_t sel_health = gt_key_assess_health(sel_key, now_ts);

        mvprintw(detail_y, 2, "Fingerprint: %s  (UIDs: %d)  Health: %s",
                 sel_key->fingerprint[0] ? sel_key->fingerprint : "N/A",
                 uid_cnt, gt_key_health_badge(sel_health));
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

    int action_y = view_top + view_h - 1;
    attrset(COLOR_PAIR(UI_COLOR_PAIR_STATUS_KEY) | A_BOLD);
    mvhline(action_y, 0, ' ', view_w);
    const char *actions = " [Ins/Spc]Sel [U]pdate [E]xport [D]el [C]reate [I]mport [T]rust [S]ign [R]evoke";
    mvprintw(action_y, 0, "%.*s", view_w - 1, actions);
    attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
}

bool gt_key_view_handle_key(int ch)
{
    if (!s_is_open) {
        return false;
    }

    switch (ch) {
        case 27:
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

/* ==========================================================================
 * 1. Create New GPG Keypair Dialog (Aligned Fields, Expiry Picker, OK/Cancel)
 * ========================================================================== */

void gt_key_view_action_create(void)
{
    int win_w = (COLS > 68) ? 66 : (COLS - 2);
    int win_h = 15;
    if (win_w < 34 || LINES < win_h + 2) return;

    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 15;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    static const char *const algo_labels[4] = {
        "RSA 3072-bit (Default)",
        "RSA 4096-bit (High Security)",
        "RSA 2048-bit (Fast / Legacy)",
        "Ed25519 / Cv25519 (Modern ECC)"
    };

    char name[128] = {0};
    char email[128] = {0};
    char comment[128] = {0};
    char passphrase[128] = {0};
    int algo_idx = 0;
    int exp_preset = 3; /* Default: 1 Year (Recommended) */
    char exp_spec[32] = {0};
    char custom_date[32] = {0};
    gt_key_compute_expire_preview(exp_preset, exp_spec, sizeof(exp_spec),
                                  custom_date, sizeof(custom_date));

    /*
     * Focus order (9 stops, Tab forward & Shift+Tab backward):
     * 0: Real Name
     * 1: Email
     * 2: Comment
     * 3: Algorithm
     * 4: Expires (Preset Selector)
     * 5: Expire Date (Interactive Calendar / YYYY-MM-DD)
     * 6: Passphrase
     * 7: [ OK ]
     * 8: [ Cancel ]
     */
    int focus = 0;
    bool confirmed = false;
    curs_set(0);

    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w,
                           " Create New GPG Keypair ", true);

        if (exp_preset != EXPIRE_PRESET_CUSTOM) {
            gt_key_compute_expire_preview(exp_preset, exp_spec, sizeof(exp_spec),
                                          custom_date, sizeof(custom_date));
        }

        ui_draw_field_label(win_y + 2, colon_x, "Real Name");
        ui_draw_text_field(win_y + 2, field_x, field_w, name, focus == 0, false);

        ui_draw_field_label(win_y + 3, colon_x, "Email");
        ui_draw_text_field(win_y + 3, field_x, field_w, email, focus == 1, false);

        ui_draw_field_label(win_y + 4, colon_x, "Comment");
        ui_draw_text_field(win_y + 4, field_x, field_w, comment, focus == 2, false);

        ui_draw_field_label(win_y + 5, colon_x, "Algorithm");
        ui_draw_selector_field(win_y + 5, field_x, field_w, algo_labels[algo_idx], focus == 3);

        ui_draw_field_label(win_y + 6, colon_x, "Expires");
        ui_draw_selector_field(win_y + 6, field_x, field_w, s_expire_labels[exp_preset], focus == 4);

        ui_draw_field_label(win_y + 7, colon_x, "Expire Date");
        ui_draw_text_field(win_y + 7, field_x, field_w, custom_date, focus == 5, false);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvprintw(win_y + 8, field_x, "%.*s", field_w,
                 (focus == 5)
                 ? "Arrows: +/-Day | [ ]: Month | < >: Year | or YYYY-MM-DD"
                 : "Left/Right on Expires for presets, or Tab to edit date");

        ui_draw_field_label(win_y + 9, colon_x, "Passphrase");
        ui_draw_text_field(win_y + 9, field_x, field_w, passphrase, focus == 6, true);

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 7) ? 0 : ((focus == 8) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) {
            break;
        }
        if (ch == '\t') {
            focus = (focus + 1) % 9;
            continue;
        }
        if (ch == KEY_BTAB) {
            focus = (focus + 8) % 9;
            continue;
        }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.x >= field_x && mev.x < field_x + field_w) {
                    if (mev.y == win_y + 2) focus = 0;
                    else if (mev.y == win_y + 3) focus = 1;
                    else if (mev.y == win_y + 4) focus = 2;
                    else if (mev.y == win_y + 5) { focus = 3; algo_idx = (algo_idx + 1) % 4; }
                    else if (mev.y == win_y + 6) { focus = 4; exp_preset = (exp_preset + 1) % EXPIRE_PRESET_COUNT; }
                    else if (mev.y == win_y + 7) focus = 5;
                    else if (mev.y == win_y + 9) focus = 6;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) {
                        focus = 7;
                        ch = '\n';
                    } else if (mev.x >= ca_x && mev.x < ca_x + 12) {
                        break;
                    }
                }
            }
            if (ch != '\n') continue;
        }

        /* Validate & submit helper triggered from OK button or Enter on last field */
        bool try_submit = false;

        if (focus == 0) {
            if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 1;
            else edit_text_buf(name, sizeof(name), ch, false);
        } else if (focus == 1) {
            if (ch == KEY_UP) focus = 0;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
            else edit_text_buf(email, sizeof(email), ch, false);
        } else if (focus == 2) {
            if (ch == KEY_UP) focus = 1;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 3;
            else edit_text_buf(comment, sizeof(comment), ch, false);
        } else if (focus == 3) {
            if (ch == KEY_LEFT) algo_idx = (algo_idx + 3) % 4;
            else if (ch == KEY_RIGHT || ch == ' ') algo_idx = (algo_idx + 1) % 4;
            else if (ch == KEY_UP) focus = 2;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 4;
        } else if (focus == 4) {
            if (ch == KEY_LEFT) exp_preset = (exp_preset + EXPIRE_PRESET_COUNT - 1) % EXPIRE_PRESET_COUNT;
            else if (ch == KEY_RIGHT || ch == ' ') exp_preset = (exp_preset + 1) % EXPIRE_PRESET_COUNT;
            else if (ch == KEY_UP) focus = 3;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = (exp_preset == EXPIRE_PRESET_CUSTOM) ? 5 : 6;
            }
        } else if (focus == 5) {
            if (ch == KEY_UP) focus = 4;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 6;
            else handle_expire_date_key(&exp_preset, custom_date, sizeof(custom_date), ch);
        } else if (focus == 6) {
            if (ch == KEY_UP) focus = 5;
            else if (ch == KEY_DOWN) focus = 7;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 7;
            else edit_text_buf(passphrase, sizeof(passphrase), ch, true);
        } else if (focus == 7) {
            if (ch == KEY_UP) focus = 6;
            else if (ch == KEY_RIGHT) focus = 8;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') try_submit = true;
        } else if (focus == 8) {
            if (ch == KEY_LEFT) focus = 7;
            else if (ch == KEY_UP) focus = 6;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
        }

        if (try_submit) {
            if (name[0] == '\0') {
                ui_status_set(UI_STATUS_WARN, "Real Name is required to create a GPG key.");
                focus = 0;
                continue;
            }
            if (exp_preset == EXPIRE_PRESET_CUSTOM && !gt_key_validate_custom_date(custom_date)) {
                ui_status_set(UI_STATUS_WARN,
                              "Invalid Expire Date '%s': use future YYYY-MM-DD.", custom_date);
                focus = 5;
                continue;
            }
            confirmed = true;
            break;
        }
    }

    if (!confirmed) {
        memset(passphrase, 0, sizeof(passphrase));
        ui_status_set(UI_STATUS_INFO, "Key creation cancelled.");
        return;
    }

    const char *final_expire = (exp_preset == EXPIRE_PRESET_CUSTOM) ? custom_date : exp_spec;

    gt_key_gen_params_t params;
    memset(&params, 0, sizeof(params));
    params.name = name;
    params.email = email[0] ? email : NULL;
    params.comment = comment[0] ? comment : NULL;
    params.algo = (algo_idx == 3) ? "ED25519" : "RSA";
    params.key_length = (algo_idx == 1) ? 4096 : ((algo_idx == 2) ? 2048 : 3072);
    params.expire_date = final_expire;
    params.passphrase = passphrase[0] ? passphrase : NULL;

    ui_status_set(UI_STATUS_INFO, "Generating keypair for '%s'... Please wait.", name);
    refresh();

    char err_buf[512] = {0};
    bool ok = gt_ops_create_key(&params, s_last_cmd, sizeof(s_last_cmd), err_buf, sizeof(err_buf));
    memset(passphrase, 0, sizeof(passphrase));

    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Created key for '%s' (expires: %s).",
                      name, (exp_preset == 6) ? "Never" : custom_date);
        gt_key_view_refresh();
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key creation failed.");
        ui_show_result_modal(" Key Creation Failed ", false,
                             "GnuPG could not generate the keypair:", err_buf, s_last_cmd);
    }
}

/* ==========================================================================
 * 2. Import & Export Keys (Showing All Files "*")
 * ========================================================================== */

void gt_key_view_action_import(void)
{
    /* Show all files ("*") so keys with any extension (.asc, .gpg, .pgp, .pub, etc.) appear */
    char *path = gt_file_dialog_show(GT_FILE_DIALOG_OPEN, "Import Key File", "*", NULL);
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

/**
 * @brief Prompt the user to choose ASCII Armor (.asc) or Binary (.gpg) export format.
 */
static bool prompt_export_format_modal(const char *title, bool *out_armor)
{
    bool armor = gt_config_get()->default_armor;
    if (!stdscr) {
        if (out_armor) *out_armor = armor;
        return true;
    }

    int win_w = (COLS > 66) ? 64 : (COLS - 2);
    int win_h = 9;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 12;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;
    int cb1_w = (field_w - 2) / 2;
    int cb2_x = field_x + cb1_w + 2;
    int cb2_w = field_w - cb1_w - 2;

    int focus = 0; /* 0 = Armor, 1 = Binary, 2 = OK, 3 = Cancel */
    bool confirmed = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, title, true);

        ui_draw_field_label(win_y + 3, colon_x, "Format");
        ui_draw_checkbox(win_y + 3, field_x, cb1_w, "ASCII Armor (.asc)", armor, focus == 0);
        ui_draw_checkbox(win_y + 3, cb2_x, cb2_w, "Binary (.gpg)", !armor, focus == 1);

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 2) ? 0 : ((focus == 3) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) break;
        if (ch == '\t') { focus = (focus + 1) % 4; continue; }
        if (ch == KEY_BTAB) { focus = (focus + 3) % 4; continue; }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 3) {
                    if (mev.x >= field_x && mev.x < field_x + cb1_w) { focus = 0; armor = !armor; }
                    else if (mev.x >= cb2_x && mev.x < cb2_x + cb2_w) { focus = 1; armor = !armor; }
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            if (ch == ' ') armor = !armor;
            else if (ch == KEY_RIGHT) focus = 1;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
        } else if (focus == 1) {
            if (ch == ' ') armor = !armor;
            else if (ch == KEY_LEFT) focus = 0;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
        } else if (focus == 2) {
            if (ch == KEY_LEFT || ch == KEY_UP) focus = 0;
            else if (ch == KEY_RIGHT) focus = 3;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 3) {
            if (ch == KEY_LEFT) focus = 2;
            else if (ch == KEY_UP) focus = 1;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
        }
    }

    if (confirmed && out_armor) {
        *out_armor = armor;
    }
    return confirmed;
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

    if (s_secret_only) {
        gt_key_view_action_export_secret();
        return;
    }

    bool armor = true;
    if (!prompt_export_format_modal(" Export Public Key Format ", &armor)) {
        ui_status_set(UI_STATUS_INFO, "Key export cancelled.");
        return;
    }

    const char *ext = armor ? ".asc" : ".gpg";
    char default_filename[128];
    char dlg_title[80];
    if (count == 1) {
        snprintf(default_filename, sizeof(default_filename), "%s%s",
                 targets[0]->key_id[0] ? targets[0]->key_id : "key", ext);
        snprintf(dlg_title, sizeof(dlg_title), "Export Public Key (%s)",
                 armor ? "ASCII Armor" : "Binary");
    } else {
        snprintf(default_filename, sizeof(default_filename), "selected-keys%s", ext);
        snprintf(dlg_title, sizeof(dlg_title), "Export %d Selected Public Keys (%s)",
                 count, armor ? "ASCII Armor" : "Binary");
    }

    /* Show all files ("*") when browsing destination directory */
    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE, dlg_title, "*", default_filename);
    if (!path) {
        ui_status_set(UI_STATUS_INFO, "Key export cancelled.");
        return;
    }

    const char *fprs[MAX_SELECTED_BATCH];
    for (int i = 0; i < count; i++) {
        fprs[i] = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
    }

    char err_buf[512] = {0};
    bool ok = gt_ops_export_keys(fprs, count, false, armor, path,
                                 s_last_cmd, sizeof(s_last_cmd),
                                 err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Exported %d public key(s) (%s) to %s",
                      count, armor ? "armored" : "binary", path);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key export failed: %.*s", 60, err_buf);
    }

    free(path);
}

void gt_key_view_action_export_secret(void)
{
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No secret key(s) available for backup export.");
        return;
    }

    bool armor = gt_config_get()->default_armor;
    char passphrase[128] = {0};
    bool confirmed = false;

    int win_w = (COLS > 70) ? 68 : (COLS - 2);
    int win_h = 13;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 14;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;
    int cb1_w = (field_w - 2) / 2;
    int cb2_x = field_x + cb1_w + 2;
    int cb2_w = field_w - cb1_w - 2;

    /* Focus: 0 = Armor, 1 = Binary, 2 = Passphrase, 3 = OK, 4 = Cancel */
    int focus = 0;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w,
                           " Export Secret Key Backup (--export-secret-keys) ", true);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_STATUS_WARN) | A_BOLD);
        mvaddstr(win_y + 2, win_x + 3,
                 "WARNING: Secret keys grant full cryptographic identity!");
        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvprintw(win_y + 3, win_x + 3,
                 "Exporting %d secret key(s) for offline backup. Store securely.", count);

        ui_draw_field_label(win_y + 5, colon_x, "Format");
        ui_draw_checkbox(win_y + 5, field_x, cb1_w, "ASCII Armor (.asc)", armor, focus == 0);
        ui_draw_checkbox(win_y + 5, cb2_x, cb2_w, "Binary (.gpg)", !armor, focus == 1);

        ui_draw_field_label(win_y + 7, colon_x, "Passphrase");
        ui_draw_text_field(win_y + 7, field_x, field_w, passphrase, focus == 2, true);

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 3) ? 0 : ((focus == 4) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) break;
        if (ch == '\t') { focus = (focus + 1) % 5; continue; }
        if (ch == KEY_BTAB) { focus = (focus + 4) % 5; continue; }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 5) {
                    if (mev.x >= field_x && mev.x < field_x + cb1_w) { focus = 0; armor = !armor; }
                    else if (mev.x >= cb2_x && mev.x < cb2_x + cb2_w) { focus = 1; armor = !armor; }
                } else if (mev.y == win_y + 7) {
                    focus = 2;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            if (ch == ' ') armor = !armor;
            else if (ch == KEY_RIGHT) focus = 1;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
        } else if (focus == 1) {
            if (ch == ' ') armor = !armor;
            else if (ch == KEY_LEFT) focus = 0;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
        } else if (focus == 2) {
            size_t plen = strlen(passphrase);
            if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                if (plen > 0) passphrase[plen - 1] = '\0';
            } else if (ch == KEY_UP) {
                focus = 0;
            } else if (ch == KEY_DOWN) {
                focus = 3;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                confirmed = true;
                break;
            } else if (ch >= 32 && ch <= 126 && plen + 1 < sizeof(passphrase)) {
                passphrase[plen] = (char)ch;
                passphrase[plen + 1] = '\0';
            }
        } else if (focus == 3) {
            if (ch == KEY_LEFT || ch == KEY_UP) focus = 2;
            else if (ch == KEY_RIGHT) focus = 4;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 4) {
            if (ch == KEY_LEFT) focus = 3;
            else if (ch == KEY_UP) focus = 2;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
        }
    }

    if (!confirmed) {
        gt_secure_zero(passphrase, sizeof(passphrase));
        ui_status_set(UI_STATUS_INFO, "Secret key backup export cancelled.");
        return;
    }

    const char *ext = armor ? ".asc" : ".gpg";
    char default_filename[128];
    if (count == 1) {
        snprintf(default_filename, sizeof(default_filename), "%s-secret-backup%s",
                 targets[0]->key_id[0] ? targets[0]->key_id : "key", ext);
    } else {
        snprintf(default_filename, sizeof(default_filename), "secret-keys-backup%s", ext);
    }

    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE,
                                     "Save Secret Key Backup File", "*", default_filename);
    if (!path) {
        gt_secure_zero(passphrase, sizeof(passphrase));
        ui_status_set(UI_STATUS_INFO, "Secret key backup export cancelled.");
        return;
    }

    const char *fprs[MAX_SELECTED_BATCH];
    for (int i = 0; i < count; i++) {
        fprs[i] = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
    }

    char err_buf[512] = {0};
    bool ok = gt_ops_export_secret_keys(fprs, count, armor, passphrase, path,
                                        s_last_cmd, sizeof(s_last_cmd),
                                        err_buf, sizeof(err_buf));
    gt_secure_zero(passphrase, sizeof(passphrase));

    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Secret key backup (%s) saved to %s",
                      armor ? "armored" : "binary", path);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Secret key backup failed: %.*s", 60, err_buf);
    }

    free(path);
}

/* ==========================================================================
 * 3. Set Owner Trust Dialog (Aligned Fields, Tab/Shift+Tab, OK/Cancel)
 * ========================================================================== */

void gt_key_view_action_trust(void)
{
    gt_key_t *targets[MAX_SELECTED_BATCH];
    bool from_marks = false;
    int count = collect_target_keys(targets, MAX_SELECTED_BATCH, &from_marks);

    if (count == 0) {
        ui_status_set(UI_STATUS_WARN, "No key selected.");
        return;
    }

    static const char *const trust_labels[5] = {
        "1 - Undefined (No trust specified)",
        "2 - Never (Do NOT trust this key)",
        "3 - Marginal (Somewhat trusted)",
        "4 - Full (Trusted to sign keys)",
        "5 - Ultimate (Your own personal key)"
    };

    int win_w = (COLS > 62) ? 60 : (COLS - 2);
    int win_h = 9;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 15;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    char target_desc[128];
    if (count == 1) {
        snprintf(target_desc, sizeof(target_desc), "%s", targets[0]->key_id);
    } else {
        snprintf(target_desc, sizeof(target_desc), "%d selected keys", count);
    }

    int trust_idx = 3; /* Default: 4 - Full */
    int focus = 0;     /* 0 = Trust Selector, 1 = OK, 2 = Cancel */
    bool confirmed = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Set Owner Trust ", true);

        ui_draw_field_label(win_y + 2, colon_x, "Target");
        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvaddstr(win_y + 2, field_x, target_desc);

        ui_draw_field_label(win_y + 4, colon_x, "Trust Level");
        ui_draw_selector_field(win_y + 4, field_x, field_w, trust_labels[trust_idx], focus == 0);

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 1) ? 0 : ((focus == 2) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) break;
        if (ch == '\t') { focus = (focus + 1) % 3; continue; }
        if (ch == KEY_BTAB) { focus = (focus + 2) % 3; continue; }
        if (ch >= '1' && ch <= '5') {
            trust_idx = ch - '1';
            focus = 1;
            continue;
        }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 4 && mev.x >= field_x && mev.x < field_x + field_w) {
                    focus = 0;
                    trust_idx = (trust_idx + 1) % 5;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) { break; }
                }
            }
            continue;
        }

        if (focus == 0) {
            if (ch == KEY_LEFT || ch == KEY_UP) trust_idx = (trust_idx + 4) % 5;
            else if (ch == KEY_RIGHT || ch == ' ') trust_idx = (trust_idx + 1) % 5;
            else if (ch == KEY_DOWN) focus = 1;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) { confirmed = true; break; }
        } else if (focus == 1) {
            if (ch == KEY_UP) focus = 0;
            else if (ch == KEY_RIGHT) focus = 2;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') { confirmed = true; break; }
        } else if (focus == 2) {
            if (ch == KEY_LEFT) focus = 1;
            else if (ch == KEY_UP) focus = 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
        }
    }

    if (!confirmed) {
        ui_status_set(UI_STATUS_INFO, "Trust change cancelled.");
        return;
    }

    gt_trust_level_t trust = gt_trust_from_code((char)('1' + trust_idx));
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
}

/* ==========================================================================
 * 4. Update Key Information Menu & Sub-Dialogs
 * ========================================================================== */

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

    static const char *const upd_items[5] = {
        "1. Add / Update User ID (Name, Email, Comment)",
        "2. Revoke a Secondary User ID",
        "3. Change Expiration Date (Primary & Subkeys)  [Batch]",
        "4. Change Owner Trust Level (1..5)             [Batch]",
        "5. Add New Subkey (Encrypt / Sign / Auth)"
    };

    int win_w = (COLS > 68) ? 66 : (COLS - 2);
    int win_h = 13;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 15;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    int sel_opt = 0;
    int m_focus = 0; /* 0 = List, 1 = OK, 2 = Cancel */
    bool picked = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Update Key Information ", true);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
        if (count == 1) {
            const char *uid_txt = (primary->uids && primary->uids->uid_string[0])
                                  ? primary->uids->uid_string : "<No UID>";
            char uid_disp[128];
            gt_utf8_format_col(uid_txt, win_w - 28, false, uid_disp, sizeof(uid_disp));
            mvprintw(win_y + 1, win_x + 3, "Key: %.16s (%s)", primary->key_id, uid_disp);
        } else {
            mvprintw(win_y + 1, win_x + 3, "Batch Selection: %d keys marked", count);
        }

        for (int i = 0; i < 5; i++) {
            char padded[128];
            gt_utf8_format_col(upd_items[i], win_w - 6, true, padded, sizeof(padded));
            attr_t row_attr = (i == sel_opt)
                              ? ((m_focus == 0 ? COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL)
                                               : COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT)) | A_BOLD)
                              : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT);
            attrset(row_attr);
            mvaddstr(win_y + 3 + i, win_x + 3, padded);
        }

        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvaddstr(win_y + 9, win_x + 3, "(Options 1, 2, 3, 5 require owning the secret key)");

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (m_focus == 1) ? 0 : ((m_focus == 2) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) break;
        if (ch == '\t') { m_focus = (m_focus + 1) % 3; continue; }
        if (ch == KEY_BTAB) { m_focus = (m_focus + 2) % 3; continue; }
        if (ch >= '1' && ch <= '5') {
            sel_opt = ch - '1';
            picked = true;
            break;
        }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                int idx = mev.y - (win_y + 3);
                if (idx >= 0 && idx < 5 && mev.x >= win_x + 3 && mev.x < win_x + win_w - 3) {
                    sel_opt = idx;
                    m_focus = 0;
                    if (mev.bstate & BUTTON1_DOUBLE_CLICKED) { picked = true; break; }
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { picked = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (m_focus == 0) {
            if (ch == KEY_UP || ch == 'k') sel_opt = (sel_opt + 4) % 5;
            else if (ch == KEY_DOWN || ch == 'j') sel_opt = (sel_opt + 1) % 5;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) { picked = true; break; }
        } else if (m_focus == 1) {
            if (ch == KEY_UP) m_focus = 0;
            else if (ch == KEY_RIGHT) m_focus = 2;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') { picked = true; break; }
        } else if (m_focus == 2) {
            if (ch == KEY_LEFT) m_focus = 1;
            else if (ch == KEY_UP) m_focus = 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
        }
    }

    if (!picked) {
        ui_status_set(UI_STATUS_INFO, "Key update cancelled.");
        return;
    }

    int choice = '1' + sel_opt;

    /* Option 4: Owner Trust */
    if (choice == '4') {
        gt_key_view_action_trust();
        return;
    }

    /* Option 1: Add / Update User ID */
    if (choice == '1') {
        int sub_h = 13;
        char name[128] = {0}, email[128] = {0}, comment[128] = {0}, pass[128] = {0};
        bool make_primary = true;
        int focus = 0; /* 0=Name, 1=Email, 2=Comment, 3=SetPrimary, 4=Pass, 5=OK, 6=Cancel */
        bool ok_pressed = false;

        while (1) {
            ui_draw_framed_box(win_y, win_x, sub_h, win_w, " Add / Update User ID ", true);

            ui_draw_field_label(win_y + 2, colon_x, "Target Key");
            attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            mvaddstr(win_y + 2, field_x, primary->key_id);

            ui_draw_field_label(win_y + 3, colon_x, "New Name");
            ui_draw_text_field(win_y + 3, field_x, field_w, name, focus == 0, false);

            ui_draw_field_label(win_y + 4, colon_x, "New Email");
            ui_draw_text_field(win_y + 4, field_x, field_w, email, focus == 1, false);

            ui_draw_field_label(win_y + 5, colon_x, "New Comment");
            ui_draw_text_field(win_y + 5, field_x, field_w, comment, focus == 2, false);

            ui_draw_field_label(win_y + 6, colon_x, "Set Primary");
            ui_draw_selector_field(win_y + 6, field_x, field_w,
                                   make_primary ? "Yes (Promote to Primary UID)" : "No (Keep Current Primary)",
                                   focus == 3);

            ui_draw_field_label(win_y + 7, colon_x, "Passphrase");
            ui_draw_text_field(win_y + 7, field_x, field_w, pass, focus == 4, true);

            int btn_y = win_y + sub_h - 2;
            int ok_x = 0, ca_x = 0;
            ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                      (focus == 5) ? 0 : ((focus == 6) ? 1 : -1),
                                      &ok_x, &ca_x);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
            refresh();

            int ch = getch();
            if (ch == 27) break;
            if (ch == '\t') { focus = (focus + 1) % 7; continue; }
            if (ch == KEY_BTAB) { focus = (focus + 6) % 7; continue; }
            if (ch == KEY_MOUSE) {
                MEVENT mev;
                if (getmouse(&mev) == OK &&
                    (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                    if (mev.x >= field_x && mev.x < field_x + field_w) {
                        if (mev.y == win_y + 3) focus = 0;
                        else if (mev.y == win_y + 4) focus = 1;
                        else if (mev.y == win_y + 5) focus = 2;
                        else if (mev.y == win_y + 6) { focus = 3; make_primary = !make_primary; }
                        else if (mev.y == win_y + 7) focus = 4;
                    } else if (mev.y == btn_y) {
                        if (mev.x >= ok_x && mev.x < ok_x + 12) { focus = 5; ch = '\n'; }
                        else if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                    }
                }
                if (ch != '\n') continue;
            }

            if (focus == 0) {
                if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 1;
                else edit_text_buf(name, sizeof(name), ch, false);
            } else if (focus == 1) {
                if (ch == KEY_UP) focus = 0;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
                else edit_text_buf(email, sizeof(email), ch, false);
            } else if (focus == 2) {
                if (ch == KEY_UP) focus = 1;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 3;
                else edit_text_buf(comment, sizeof(comment), ch, false);
            } else if (focus == 3) {
                if (ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') make_primary = !make_primary;
                else if (ch == KEY_UP) focus = 2;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 4;
            } else if (focus == 4) {
                if (ch == KEY_UP) focus = 3;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 5;
                else edit_text_buf(pass, sizeof(pass), ch, true);
            } else if (focus == 5) {
                if (ch == KEY_UP) focus = 4;
                else if (ch == KEY_RIGHT) focus = 6;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                    if (name[0] == '\0') {
                        ui_status_set(UI_STATUS_WARN, "New Name is required.");
                        focus = 0;
                        continue;
                    }
                    ok_pressed = true;
                    break;
                }
            } else if (focus == 6) {
                if (ch == KEY_LEFT) focus = 5;
                else if (ch == KEY_UP) focus = 4;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
            }
        }

        if (!ok_pressed) {
            memset(pass, 0, sizeof(pass));
            ui_status_set(UI_STATUS_INFO, "Add UID cancelled.");
            return;
        }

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

        int max_show = (uid_count > 6) ? 6 : uid_count;
        int sub_h = max_show + 8;
        int uid_sel = 0;
        int focus = 0; /* 0=List, 1=Passphrase, 2=OK, 3=Cancel */
        char pass[128] = {0};
        bool ok_pressed = false;

        while (1) {
            ui_draw_framed_box(win_y, win_x, sub_h, win_w, " Revoke Secondary User ID ", true);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
            mvprintw(win_y + 1, win_x + 3, "Select User ID on %s to revoke:", primary->key_id);

            for (int i = 0; i < max_show; i++) {
                char row_lbl[256];
                snprintf(row_lbl, sizeof(row_lbl), " %d. %.240s", i + 1, uid_arr[i]->uid_string);
                char u_disp[256];
                gt_utf8_format_col(row_lbl, win_w - 6, true, u_disp, sizeof(u_disp));
                attrset(i == uid_sel
                        ? ((focus == 0 ? COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL)
                                       : COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT)) | A_BOLD)
                        : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT));
                mvaddstr(win_y + 2 + i, win_x + 3, u_disp);
            }

            int pass_y = win_y + 3 + max_show;
            ui_draw_field_label(pass_y, colon_x, "Passphrase");
            ui_draw_text_field(pass_y, field_x, field_w, pass, focus == 1, true);

            int btn_y = win_y + sub_h - 2;
            int ok_x = 0, ca_x = 0;
            ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                      (focus == 2) ? 0 : ((focus == 3) ? 1 : -1),
                                      &ok_x, &ca_x);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
            refresh();

            int ch = getch();
            if (ch == 27) break;
            if (ch == '\t') { focus = (focus + 1) % 4; continue; }
            if (ch == KEY_BTAB) { focus = (focus + 3) % 4; continue; }
            if (ch == KEY_MOUSE) {
                MEVENT mev;
                if (getmouse(&mev) == OK &&
                    (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                    int idx = mev.y - (win_y + 2);
                    if (idx >= 0 && idx < max_show) { uid_sel = idx; focus = 0; }
                    else if (mev.y == pass_y) focus = 1;
                    else if (mev.y == btn_y) {
                        if (mev.x >= ok_x && mev.x < ok_x + 12) { ok_pressed = true; break; }
                        if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                    }
                }
                continue;
            }

            if (focus == 0) {
                if (ch == KEY_UP && uid_sel > 0) uid_sel--;
                else if (ch == KEY_DOWN) {
                    if (uid_sel + 1 < max_show) uid_sel++;
                    else focus = 1;
                } else if (ch >= '1' && ch < '1' + max_show) {
                    uid_sel = ch - '1';
                    focus = 2;
                } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
            } else if (focus == 1) {
                if (ch == KEY_UP) focus = 0;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
                else edit_text_buf(pass, sizeof(pass), ch, true);
            } else if (focus == 2) {
                if (ch == KEY_UP) focus = 1;
                else if (ch == KEY_RIGHT) focus = 3;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') { ok_pressed = true; break; }
            } else if (focus == 3) {
                if (ch == KEY_LEFT) focus = 2;
                else if (ch == KEY_UP) focus = 1;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
            }
        }

        if (ok_pressed) {
            char err_buf[512] = {0};
            bool ok = gt_ops_revoke_uid(primary_fpr, uid_arr[uid_sel]->uid_string, pass,
                                        s_last_cmd, sizeof(s_last_cmd),
                                        err_buf, sizeof(err_buf));
            memset(pass, 0, sizeof(pass));
            if (ok) {
                ui_status_set(UI_STATUS_SUCCESS, "Revoked UID '%s'.", uid_arr[uid_sel]->uid_string);
                gt_key_view_refresh();
            } else {
                ui_status_set(UI_STATUS_ERROR, "Revoke UID failed: %.*s", 60, err_buf);
            }
        } else {
            memset(pass, 0, sizeof(pass));
            ui_status_set(UI_STATUS_INFO, "UID revocation cancelled.");
        }
        return;
    }

    /* Option 3: Change Expiration Date (Batch-Capable, with Interactive Expiry Picker) */
    if (choice == '3') {
        int sub_h = 13;
        int exp_preset = 3;
        char exp_spec[32] = {0};
        char custom_date[32] = {0};
        gt_key_compute_expire_preview(exp_preset, exp_spec, sizeof(exp_spec),
                                      custom_date, sizeof(custom_date));
        bool inc_subs = true;
        char pass[128] = {0};
        int focus = 0; /* 0=Expires, 1=ExpireDate, 2=Subkeys, 3=Passphrase, 4=OK, 5=Cancel */
        bool ok_pressed = false;

        while (1) {
            ui_draw_framed_box(win_y, win_x, sub_h, win_w, " Change Key Expiration ", true);
            if (exp_preset != EXPIRE_PRESET_CUSTOM) {
                gt_key_compute_expire_preview(exp_preset, exp_spec, sizeof(exp_spec),
                                              custom_date, sizeof(custom_date));
            }

            ui_draw_field_label(win_y + 2, colon_x, "Target");
            attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            mvprintw(win_y + 2, field_x, "%d key(s)", count);

            ui_draw_field_label(win_y + 3, colon_x, "Expires");
            ui_draw_selector_field(win_y + 3, field_x, field_w, s_expire_labels[exp_preset], focus == 0);

            ui_draw_field_label(win_y + 4, colon_x, "Expire Date");
            ui_draw_text_field(win_y + 4, field_x, field_w, custom_date, focus == 1, false);

            ui_draw_field_label(win_y + 6, colon_x, "Subkeys");
            ui_draw_selector_field(win_y + 6, field_x, field_w,
                                   inc_subs ? "Yes (Update Primary & All Subkeys)" : "No (Primary Key Only)",
                                   focus == 2);

            ui_draw_field_label(win_y + 7, colon_x, "Passphrase");
            ui_draw_text_field(win_y + 7, field_x, field_w, pass, focus == 3, true);

            int btn_y = win_y + sub_h - 2;
            int ok_x = 0, ca_x = 0;
            ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                      (focus == 4) ? 0 : ((focus == 5) ? 1 : -1),
                                      &ok_x, &ca_x);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
            refresh();

            int ch = getch();
            if (ch == 27) break;
            if (ch == '\t') { focus = (focus + 1) % 6; continue; }
            if (ch == KEY_BTAB) { focus = (focus + 5) % 6; continue; }
            if (ch == KEY_MOUSE) {
                MEVENT mev;
                if (getmouse(&mev) == OK &&
                    (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                    if (mev.x >= field_x && mev.x < field_x + field_w) {
                        if (mev.y == win_y + 3) { focus = 0; exp_preset = (exp_preset + 1) % EXPIRE_PRESET_COUNT; }
                        else if (mev.y == win_y + 4) focus = 1;
                        else if (mev.y == win_y + 6) { focus = 2; inc_subs = !inc_subs; }
                        else if (mev.y == win_y + 7) focus = 3;
                    } else if (mev.y == btn_y) {
                        if (mev.x >= ok_x && mev.x < ok_x + 12) { focus = 4; ch = '\n'; }
                        else if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                    }
                }
                if (ch != '\n') continue;
            }

            if (focus == 0) {
                if (ch == KEY_LEFT) exp_preset = (exp_preset + EXPIRE_PRESET_COUNT - 1) % EXPIRE_PRESET_COUNT;
                else if (ch == KEY_RIGHT || ch == ' ') exp_preset = (exp_preset + 1) % EXPIRE_PRESET_COUNT;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                    focus = (exp_preset == EXPIRE_PRESET_CUSTOM) ? 1 : 2;
                }
            } else if (focus == 1) {
                if (ch == KEY_UP) focus = 0;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
                else handle_expire_date_key(&exp_preset, custom_date, sizeof(custom_date), ch);
            } else if (focus == 2) {
                if (ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') inc_subs = !inc_subs;
                else if (ch == KEY_UP) focus = 1;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 3;
            } else if (focus == 3) {
                if (ch == KEY_UP) focus = 2;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 4;
                else edit_text_buf(pass, sizeof(pass), ch, true);
            } else if (focus == 4) {
                if (ch == KEY_UP) focus = 3;
                else if (ch == KEY_RIGHT) focus = 5;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                    if (exp_preset == EXPIRE_PRESET_CUSTOM && !gt_key_validate_custom_date(custom_date)) {
                        ui_status_set(UI_STATUS_WARN, "Invalid Expire Date '%s': use future YYYY-MM-DD.", custom_date);
                        focus = 1;
                        continue;
                    }
                    ok_pressed = true;
                    break;
                }
            } else if (focus == 5) {
                if (ch == KEY_LEFT) focus = 4;
                else if (ch == KEY_UP) focus = 3;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
            }
        }

        if (!ok_pressed) {
            memset(pass, 0, sizeof(pass));
            ui_status_set(UI_STATUS_INFO, "Expiration update cancelled.");
            return;
        }

        const char *final_exp = (exp_preset == EXPIRE_PRESET_CUSTOM) ? custom_date : exp_spec;
        int updated = 0;
        char err_buf[512] = {0};

        for (int i = 0; i < count; i++) {
            const char *fpr = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
            if (gt_ops_set_expire(fpr, final_exp, inc_subs, pass,
                                  s_last_cmd, sizeof(s_last_cmd),
                                  err_buf, sizeof(err_buf))) {
                updated++;
            }
        }
        memset(pass, 0, sizeof(pass));

        if (updated == count) {
            ui_status_set(UI_STATUS_SUCCESS, "Updated expiration to '%s' on %d key(s).", final_exp, updated);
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
        static const char *const sub_algos[4] = { "rsa3072", "rsa4096", "ed25519", "cv25519" };
        static const char *const sub_usages[3] = { "encr", "sign", "auth" };
        static const char *const sub_usage_lbls[3] = {
            "Encrypt (encr)",
            "Sign (sign)",
            "Authenticate (auth)"
        };

        int sub_h = 13;
        int algo_idx = 0;
        int usage_idx = 0;
        int exp_preset = 3;
        char exp_spec[32] = {0};
        char custom_date[32] = {0};
        gt_key_compute_expire_preview(exp_preset, exp_spec, sizeof(exp_spec),
                                      custom_date, sizeof(custom_date));
        char pass[128] = {0};
        int focus = 0; /* 0=Algo, 1=Usage, 2=Expires, 3=ExpireDate, 4=Pass, 5=OK, 6=Cancel */
        bool ok_pressed = false;

        while (1) {
            ui_draw_framed_box(win_y, win_x, sub_h, win_w, " Add New Subkey ", true);
            if (exp_preset != EXPIRE_PRESET_CUSTOM) {
                gt_key_compute_expire_preview(exp_preset, exp_spec, sizeof(exp_spec),
                                              custom_date, sizeof(custom_date));
            }

            ui_draw_field_label(win_y + 2, colon_x, "Target Key");
            attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            mvaddstr(win_y + 2, field_x, primary->key_id);

            ui_draw_field_label(win_y + 3, colon_x, "Algorithm");
            ui_draw_selector_field(win_y + 3, field_x, field_w, sub_algos[algo_idx], focus == 0);

            ui_draw_field_label(win_y + 4, colon_x, "Usage");
            ui_draw_selector_field(win_y + 4, field_x, field_w, sub_usage_lbls[usage_idx], focus == 1);

            ui_draw_field_label(win_y + 5, colon_x, "Expires");
            ui_draw_selector_field(win_y + 5, field_x, field_w, s_expire_labels[exp_preset], focus == 2);

            ui_draw_field_label(win_y + 6, colon_x, "Expire Date");
            ui_draw_text_field(win_y + 6, field_x, field_w, custom_date, focus == 3, false);

            ui_draw_field_label(win_y + 8, colon_x, "Passphrase");
            ui_draw_text_field(win_y + 8, field_x, field_w, pass, focus == 4, true);

            int btn_y = win_y + sub_h - 2;
            int ok_x = 0, ca_x = 0;
            ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                      (focus == 5) ? 0 : ((focus == 6) ? 1 : -1),
                                      &ok_x, &ca_x);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
            refresh();

            int ch = getch();
            if (ch == 27) break;
            if (ch == '\t') { focus = (focus + 1) % 7; continue; }
            if (ch == KEY_BTAB) { focus = (focus + 6) % 7; continue; }
            if (ch == KEY_MOUSE) {
                MEVENT mev;
                if (getmouse(&mev) == OK &&
                    (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                    if (mev.x >= field_x && mev.x < field_x + field_w) {
                        if (mev.y == win_y + 3) { focus = 0; algo_idx = (algo_idx + 1) % 4; }
                        else if (mev.y == win_y + 4) { focus = 1; usage_idx = (usage_idx + 1) % 3; }
                        else if (mev.y == win_y + 5) { focus = 2; exp_preset = (exp_preset + 1) % EXPIRE_PRESET_COUNT; }
                        else if (mev.y == win_y + 6) focus = 3;
                        else if (mev.y == win_y + 8) focus = 4;
                    } else if (mev.y == btn_y) {
                        if (mev.x >= ok_x && mev.x < ok_x + 12) { focus = 5; ch = '\n'; }
                        else if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                    }
                }
                if (ch != '\n') continue;
            }

            if (focus == 0) {
                if (ch == KEY_LEFT) algo_idx = (algo_idx + 3) % 4;
                else if (ch == KEY_RIGHT || ch == ' ') algo_idx = (algo_idx + 1) % 4;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 1;
            } else if (focus == 1) {
                if (ch == KEY_LEFT) usage_idx = (usage_idx + 2) % 3;
                else if (ch == KEY_RIGHT || ch == ' ') usage_idx = (usage_idx + 1) % 3;
                else if (ch == KEY_UP) focus = 0;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 2;
            } else if (focus == 2) {
                if (ch == KEY_LEFT) exp_preset = (exp_preset + EXPIRE_PRESET_COUNT - 1) % EXPIRE_PRESET_COUNT;
                else if (ch == KEY_RIGHT || ch == ' ') exp_preset = (exp_preset + 1) % EXPIRE_PRESET_COUNT;
                else if (ch == KEY_UP) focus = 1;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                    focus = (exp_preset == EXPIRE_PRESET_CUSTOM) ? 3 : 4;
                }
            } else if (focus == 3) {
                if (ch == KEY_UP) focus = 2;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 4;
                else handle_expire_date_key(&exp_preset, custom_date, sizeof(custom_date), ch);
            } else if (focus == 4) {
                if (ch == KEY_UP) focus = 3;
                else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 5;
                else edit_text_buf(pass, sizeof(pass), ch, true);
            } else if (focus == 5) {
                if (ch == KEY_UP) focus = 4;
                else if (ch == KEY_RIGHT) focus = 6;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                    if (exp_preset == EXPIRE_PRESET_CUSTOM && !gt_key_validate_custom_date(custom_date)) {
                        ui_status_set(UI_STATUS_WARN, "Invalid Expire Date '%s': use future YYYY-MM-DD.", custom_date);
                        focus = 3;
                        continue;
                    }
                    ok_pressed = true;
                    break;
                }
            } else if (focus == 6) {
                if (ch == KEY_LEFT) focus = 5;
                else if (ch == KEY_UP) focus = 4;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
            }
        }

        if (!ok_pressed) {
            memset(pass, 0, sizeof(pass));
            ui_status_set(UI_STATUS_INFO, "Add subkey cancelled.");
            return;
        }

        const char *final_exp = (exp_preset == EXPIRE_PRESET_CUSTOM) ? custom_date : exp_spec;
        ui_status_set(UI_STATUS_INFO, "Generating new subkey on %s...", primary->key_id);
        refresh();

        char err_buf[512] = {0};
        bool ok = gt_ops_add_subkey(primary_fpr,
                                    sub_algos[algo_idx],
                                    sub_usages[usage_idx],
                                    final_exp,
                                    pass,
                                    s_last_cmd, sizeof(s_last_cmd),
                                    err_buf, sizeof(err_buf));
        memset(pass, 0, sizeof(pass));

        if (ok) {
            ui_status_set(UI_STATUS_SUCCESS, "Added new %s subkey to %s.",
                          sub_algos[algo_idx], primary->key_id);
            gt_key_view_refresh();
        } else {
            ui_status_set(UI_STATUS_ERROR, "Add subkey failed: %.*s", 60, err_buf);
        }
        return;
    }
}

/* ==========================================================================
 * 5. Sign, Delete, Revoke & Command Preview Actions
 * ========================================================================== */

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

    int win_w = (COLS > 64) ? 62 : (COLS - 2);
    int win_h = 9;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 15;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    bool delete_both = false;
    int focus = 2; /* Default focus on [ Cancel ] for destructive action safety! (0=Scope, 1=OK, 2=Cancel) */
    bool confirmed = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Confirm Key Deletion ", true);

        ui_draw_field_label(win_y + 2, colon_x, "Target");
        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        if (count == 1) {
            mvprintw(win_y + 2, field_x, "Key %s", targets[0]->key_id);
        } else {
            mvprintw(win_y + 2, field_x, "%d selected keys", count);
        }

        ui_draw_field_label(win_y + 4, colon_x, "Delete Scope");
        ui_draw_selector_field(win_y + 4, field_x, field_w,
                               delete_both
                               ? "Secret + Public Keys (Complete Removal)"
                               : (s_secret_only ? "Secret Keyring Only" : "Public Keyring Only"),
                               focus == 0);

        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 1) ? 0 : ((focus == 2) ? 1 : -1),
                                  &ok_x, &ca_x);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27 || ch == 'n' || ch == 'N') break;
        if (ch == 'y' || ch == 'Y') { confirmed = true; break; }
        if (ch == 'a' || ch == 'A') { delete_both = true; confirmed = true; break; }
        if (ch == '\t') { focus = (focus + 1) % 3; continue; }
        if (ch == KEY_BTAB) { focus = (focus + 2) % 3; continue; }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 4 && mev.x >= field_x && mev.x < field_x + field_w) {
                    focus = 0;
                    delete_both = !delete_both;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            if (ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') delete_both = !delete_both;
            else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) focus = 1;
        } else if (focus == 1) {
            if (ch == KEY_UP) focus = 0;
            else if (ch == KEY_RIGHT) focus = 2;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') { confirmed = true; break; }
        } else if (focus == 2) {
            if (ch == KEY_LEFT) focus = 1;
            else if (ch == KEY_UP) focus = 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
        }
    }

    if (confirmed) {
        const char *fprs[MAX_SELECTED_BATCH];
        for (int i = 0; i < count; i++) {
            fprs[i] = targets[i]->fingerprint[0] ? targets[i]->fingerprint : targets[i]->key_id;
        }

        char err_buf[512] = {0};
        bool ok = gt_ops_delete_keys(fprs, count, s_secret_only, delete_both,
                                     s_last_cmd, sizeof(s_last_cmd),
                                     err_buf, sizeof(err_buf));
    if (ok) {
        ui_status_set(UI_STATUS_SUCCESS, "Deleted %d key(s).", count);
        gt_key_view_refresh();
    } else {
        ui_status_set(UI_STATUS_ERROR, "Key deletion failed.");
        ui_show_result_modal(" Key Deletion Failed ", false,
                             "GnuPG could not delete the selected key(s) (tip: choose Secret+Public scope):",
                             err_buf, s_last_cmd);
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

    char *path = gt_file_dialog_show(GT_FILE_DIALOG_SAVE, "Generate Revocation Certificate", "*", default_name);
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
    int win_h = (LINES > 20) ? 19 : (LINES - 2);
    if (win_w < 24 || win_h < 10) {
        return;
    }

    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int list_h = win_h - 9;
    if (list_h < 3) list_h = 3;

    int total = ui_status_get_cmd_history_count();
    int cur = 0;
    int scroll = 0;

    curs_set(0);
    while (1) {
        char title[80];
        snprintf(title, sizeof(title), " GPG Command History Log (%d recorded) ", total);
        ui_draw_framed_box(win_y, win_x, win_h, win_w, title, true);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
        mvaddstr(win_y + 1, win_x + 2,
                 "Up/Down: Browse | PgUp/PgDn: Page | Esc/Enter: Close");

        int inner_w = win_w - 4;
        for (int r = 0; r < list_h; r++) {
            int idx = scroll + r;
            int ry = win_y + 2 + r;
            if (idx < total) {
                char ts[16] = {0};
                const char *entry = ui_status_get_cmd_history_entry(idx, ts, sizeof(ts));
                attr_t attr = (idx == cur)
                              ? (COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD)
                              : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT);
                attrset(attr);
                mvhline(ry, win_x + 2, ' ', inner_w);
                char line_buf[512];
                snprintf(line_buf, sizeof(line_buf), "%2d. [%s] %s",
                         idx + 1, ts, entry ? entry : "");
                char fitted[512];
                gt_utf8_format_col(line_buf, inner_w - 1, false, fitted, sizeof(fitted));
                mvaddstr(ry, win_x + 2, fitted);
            } else {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT));
                mvhline(ry, win_x + 2, ' ', inner_w);
                if (r == 0 && total == 0) {
                    mvaddstr(ry, win_x + 3, "(No GPG commands executed yet)");
                }
            }
        }

        /* Full wrapped command detail pane for the highlighted entry */
        int det_y = win_y + 2 + list_h + 1;
        attrset(COLOR_PAIR(UI_COLOR_PAIR_BORDER));
        mvhline(det_y - 1, win_x + 1, ACS_HLINE, win_w - 2);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
        mvaddstr(det_y - 1, win_x + 3, " Full Command ");

        const char *full_cmd = (total > 0)
                               ? ui_status_get_cmd_history_entry(cur, NULL, 0)
                               : ui_status_get_command();
        if (!full_cmd) full_cmd = "";
        size_t flen = strlen(full_cmd);
        int wrap_w = win_w - 6;
        attrset(COLOR_PAIR(UI_COLOR_PAIR_CMDBAR));
        for (int row = 0; row < 3; row++) {
            mvhline(det_y + row, win_x + 2, ' ', inner_w);
            size_t off = (size_t)row * (size_t)wrap_w;
            if (off < flen) {
                mvprintw(det_y + row, win_x + 3, "%.*s", wrap_w, full_cmd + off);
            }
        }

        const char *btn = "[  Close  ]";
        attrset(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
        int bx = win_x + (win_w - (int)strlen(btn)) / 2;
        int by = win_y + win_h - 2;
        mvaddstr(by, bx, btn);
        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27 || ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == 'q' || ch == 'Q') {
            break;
        }
        if (total == 0) continue;

        if (ch == KEY_UP || ch == 'k') {
            if (cur > 0) {
                cur--;
                if (cur < scroll) scroll = cur;
            }
        } else if (ch == KEY_DOWN || ch == 'j') {
            if (cur + 1 < total) {
                cur++;
                if (cur >= scroll + list_h) scroll = cur - list_h + 1;
            }
        } else if (ch == KEY_PPAGE) {
            cur -= list_h;
            if (cur < 0) cur = 0;
            scroll = cur;
        } else if (ch == KEY_NPAGE) {
            cur += list_h;
            if (cur >= total) cur = total - 1;
            if (cur >= scroll + list_h) scroll = cur - list_h + 1;
        } else if (ch == KEY_HOME) {
            cur = 0;
            scroll = 0;
        } else if (ch == KEY_END) {
            cur = total - 1;
            scroll = (total > list_h) ? (total - list_h) : 0;
        } else if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y >= win_y + 2 && mev.y < win_y + 2 + list_h) {
                    int idx = scroll + (mev.y - (win_y + 2));
                    if (idx >= 0 && idx < total) cur = idx;
                } else if (mev.y == by) {
                    break;
                }
            }
        }
    }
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
