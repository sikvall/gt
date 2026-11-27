/**
 * @file crypto_view.c
 * @brief Implementation of interactive Crypto modals (Encrypt, Decrypt, Sign, Verify).
 *
 * Renders UEI-tema framed modal dialogs with colon-aligned right-justified
 * field labels, distinct recessed field backgrounds, Tab/Shift+Tab navigation,
 * automatic filtering of expired/revoked/incapable keys, and full multi-line
 * scrollable GPG diagnostic modals so error details are never truncated.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/crypto_view.h"
#include "ui/editor.h"
#include "ui/key_view.h"
#include "ui/file_dialog.h"
#include "ui/colors.h"
#include "ui/status.h"
#include "ui/utf8_util.h"
#include "model/key.h"
#include "gpg/gpg_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curses.h>

#define MAX_CRYPTO_KEYS 128

/* ==========================================================================
 * Shared Modal Helpers
 * ========================================================================== */

/**
 * @brief Read raw bytes from disk (supports both ASCII .asc and binary .gpg).
 */
static char *read_raw_file(const char *path, size_t *out_len)
{
    if (out_len) *out_len = 0;
    if (!path || path[0] == '\0') return NULL;

    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[n] = '\0';
    if (out_len) *out_len = n;
    return buf;
}

/**
 * @brief Format a compact single-line label for a key ("KEYID  Name <email>").
 */
static void format_key_summary(const gt_key_t *k, char *dst, size_t cap)
{
    if (!k) {
        snprintf(dst, cap, "(None)");
        return;
    }
    const char *id = k->key_id[0] ? k->key_id : k->fingerprint;
    const char *uid = (k->uids && k->uids->uid_string[0]) ? k->uids->uid_string : "(No User ID)";
    snprintf(dst, cap, "%.16s  %.100s", id, uid);
}

/* ==========================================================================
 * 1. Encrypt Message Modal (Public-Key Multi-Recipient & Symmetric)
 * ========================================================================== */

void gt_crypto_action_encrypt(void)
{
    gt_key_view_close();
    gt_editor_open();

    if (gt_editor_is_empty()) {
        char *fpath = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                          "Editor Empty: Choose File to Encrypt (or Cancel to Type)",
                                          "*", "");
        if (!fpath) {
            ui_status_set(UI_STATUS_INFO,
                          "Type your Markdown message in the editor, then press Ctrl+E to Encrypt.");
            return;
        }
        if (!gt_editor_load_file(fpath)) {
            ui_status_set(UI_STATUS_ERROR, "Could not load file: %s", fpath);
            free(fpath);
            return;
        }
        free(fpath);
    }

    gt_keyring_t pub_ring;
    gt_keyring_t sec_ring;
    gt_keyring_init(&pub_ring);
    gt_keyring_init(&sec_ring);
    gt_ops_list_keys(&pub_ring, false, NULL, NULL, 0);
    gt_ops_list_keys(&sec_ring, true, NULL, NULL, 0);

    /*
     * Filter public keys to those with usable [E] encryption capability
     * (excluding expired, revoked, disabled, or sign-only keys so GPG never
     * aborts with "unusable public key"), and filter secret keys to those
     * with usable [S] signing capability.
     */
    gt_key_t *enc_keys[MAX_CRYPTO_KEYS];
    int enc_count = 0;
    int skipped_pub = 0;
    for (gt_key_t *k = pub_ring.head; k; k = k->next) {
        if (k->usable_encrypt) {
            if (enc_count < MAX_CRYPTO_KEYS) {
                enc_keys[enc_count++] = k;
            }
        } else {
            skipped_pub++;
        }
    }

    gt_key_t *sign_keys[MAX_CRYPTO_KEYS];
    int sign_count = 0;
    for (gt_key_t *sk = sec_ring.head; sk; sk = sk->next) {
        if (sk->usable_sign && sign_count < MAX_CRYPTO_KEYS) {
            sign_keys[sign_count++] = sk;
        }
    }

    bool symmetric_mode = (enc_count == 0);
    /*
     * Focus stops (6 total, Tab forward / Shift+Tab backward):
     * 0: Mode selector
     * 1: Recipients list (skipped automatically when symmetric_mode == true)
     * 2: Also Sign selector
     * 3: Passphrase input field
     * 4: [ OK ]
     * 5: [ Cancel ]
     */
    int focus = symmetric_mode ? 3 : 1;
    int cursor_idx = 0;
    int scroll_idx = 0;
    int signer_idx = -1;
    char passphrase[128] = {0};
    bool confirmed = false;

    int win_w = (COLS > 76) ? 74 : (COLS - 2);
    int win_h = (LINES > 22) ? 20 : (LINES - 2);
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 14;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;
    int list_rows = win_h - 11;
    if (list_rows < 3) list_rows = 3;

    curs_set(0);

    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w,
                           " Encrypt Message (OpenPGP ASCII-Armored) ", true);

        /* Mode selector (colon-aligned) */
        ui_draw_field_label(win_y + 1, colon_x, "Mode");
        ui_draw_selector_field(win_y + 1, field_x, field_w,
                               symmetric_mode
                               ? "Symmetric Passphrase (--symmetric)"
                               : "Public-Key Recipients (--encrypt -r)",
                               focus == 0);

        /* Count marked recipients so active fallback cursor row stays obvious */
        int marked_count = 0;
        for (int i = 0; i < enc_count; i++) {
            if (enc_keys[i]->is_selected) marked_count++;
        }

        /* Recipient key list header */
        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL));
        if (symmetric_mode) {
            mvaddstr(win_y + 3, win_x + 3,
                     "Recipients (disabled in Symmetric mode - use Mode selector above):");
        } else if (skipped_pub > 0) {
            mvprintw(win_y + 3, win_x + 3,
                     "Recipients (%d usable; %d expired/sign-only hidden | Space marks [x]):",
                     enc_count, skipped_pub);
        } else {
            mvaddstr(win_y + 3, win_x + 3,
                     "Recipients (Up/Down, Space/Ins marks [x], Tab advances fields):");
        }

        for (int r = 0; r < list_rows; r++) {
            int k_idx = scroll_idx + r;
            int ry = win_y + 4 + r;
            gt_key_t *k = (k_idx >= 0 && k_idx < enc_count) ? enc_keys[k_idx] : NULL;

            bool is_cursor = (!symmetric_mode && k != NULL && k_idx == cursor_idx);
            attr_t row_attr = COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT);
            if (is_cursor && focus == 1) {
                row_attr = COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD;
            } else if (k && k->is_selected) {
                row_attr = COLOR_PAIR(UI_COLOR_PAIR_KEY_TAGGED) | A_BOLD;
            } else if (is_cursor && marked_count == 0) {
                /* Keep implicit cursor target highlighted even when Tab moves to Also Sign/OK */
                row_attr = COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT) | A_BOLD;
            }

            attrset(row_attr);
            mvhline(ry, win_x + 3, ' ', win_w - 6);

            if (k) {
                char sum[160];
                format_key_summary(k, sum, sizeof(sum));
                char mark_ch = k->is_selected ? 'x' : ((is_cursor && marked_count == 0) ? '>' : ' ');
                char row_str[200];
                snprintf(row_str, sizeof(row_str), " [%c] %s", mark_ch, sum);
                char fitted[200];
                gt_utf8_format_col(row_str, win_w - 7, false, fitted, sizeof(fitted));
                mvaddstr(ry, win_x + 3, fitted);
            } else if (r == 0 && enc_count == 0) {
                mvaddstr(ry, win_x + 4, "(No usable encryption keys in keyring - using Symmetric mode)");
            }
        }

        /* Optional Signer selector (colon-aligned) */
        int sign_y = win_y + 5 + list_rows;
        ui_draw_field_label(sign_y, colon_x, "Also Sign");
        char signer_lbl[128];
        if (signer_idx < 0 || sign_count == 0) {
            snprintf(signer_lbl, sizeof(signer_lbl), "%s",
                     sign_count > 0 ? "None (Do not sign)" : "None (No usable secret keys)");
        } else {
            format_key_summary(sign_keys[signer_idx], signer_lbl, sizeof(signer_lbl));
        }
        ui_draw_selector_field(sign_y, field_x, field_w, signer_lbl, focus == 2);

        /* Passphrase row (colon-aligned) */
        int pass_y = sign_y + 1;
        ui_draw_field_label(pass_y, colon_x, "Passphrase");
        ui_draw_text_field(pass_y, field_x, field_w, passphrase, focus == 3, true);

        /* Bottom [ OK ] and [ Cancel ] buttons */
        int btn_y = win_y + win_h - 2;
        int ok_x = 0, ca_x = 0;
        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                  (focus == 4) ? 0 : ((focus == 5) ? 1 : -1),
                                  &ok_x, &ca_x);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        int ch = getch();
        if (ch == 27) {
            break;
        }
        if (ch == KEY_F(2) && enc_count > 0) {
            symmetric_mode = !symmetric_mode;
            focus = symmetric_mode ? 3 : 1;
            continue;
        }
        if (ch == '\t') {
            focus = (focus + 1) % 6;
            if (symmetric_mode && focus == 1) focus = 2;
            continue;
        }
        if (ch == KEY_BTAB) {
            focus = (focus + 5) % 6;
            if (symmetric_mode && focus == 1) focus = 0;
            continue;
        }
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 1 && enc_count > 0) {
                    focus = 0;
                    symmetric_mode = !symmetric_mode;
                } else if (!symmetric_mode && mev.y >= win_y + 4 && mev.y < win_y + 4 + list_rows) {
                    int idx = scroll_idx + (mev.y - (win_y + 4));
                    if (idx >= 0 && idx < enc_count) {
                        focus = 1;
                        cursor_idx = idx;
                        enc_keys[idx]->is_selected = !enc_keys[idx]->is_selected;
                    }
                } else if (mev.y == sign_y && sign_count > 0) {
                    focus = 2;
                    signer_idx++;
                    if (signer_idx >= sign_count) signer_idx = -1;
                } else if (mev.y == pass_y) {
                    focus = 3;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            if ((ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') && enc_count > 0) {
                symmetric_mode = !symmetric_mode;
            } else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = symmetric_mode ? 2 : 1;
            }
        } else if (focus == 1 && !symmetric_mode) {
            if (ch == KEY_UP) {
                if (cursor_idx > 0) {
                    cursor_idx--;
                    if (cursor_idx < scroll_idx) scroll_idx = cursor_idx;
                } else {
                    focus = 0;
                }
            } else if (ch == KEY_DOWN) {
                if (cursor_idx + 1 < enc_count) {
                    cursor_idx++;
                    if (cursor_idx >= scroll_idx + list_rows) {
                        scroll_idx = cursor_idx - list_rows + 1;
                    }
                } else {
                    focus = 2;
                }
            } else if (ch == ' ' || ch == KEY_IC) {
                if (cursor_idx >= 0 && cursor_idx < enc_count) {
                    enc_keys[cursor_idx]->is_selected = !enc_keys[cursor_idx]->is_selected;
                    if (ch == KEY_IC && cursor_idx + 1 < enc_count) {
                        cursor_idx++;
                        if (cursor_idx >= scroll_idx + list_rows) {
                            scroll_idx = cursor_idx - list_rows + 1;
                        }
                    }
                }
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = 4; /* Advance focus to [ OK ] button */
            }
        } else if (focus == 2) {
            if ((ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') && sign_count > 0) {
                if (ch == KEY_LEFT) {
                    signer_idx--;
                    if (signer_idx < -1) signer_idx = sign_count - 1;
                } else {
                    signer_idx++;
                    if (signer_idx >= sign_count) signer_idx = -1;
                }
            } else if (ch == KEY_UP) {
                focus = symmetric_mode ? 0 : 1;
            } else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = 3;
            }
        } else if (focus == 3) {
            size_t plen = strlen(passphrase);
            if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                if (plen > 0) passphrase[plen - 1] = '\0';
            } else if (ch == KEY_UP) {
                focus = 2;
            } else if (ch == KEY_DOWN) {
                focus = 4;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                confirmed = true;
                break;
            } else if (ch >= 32 && ch <= 126 && plen + 1 < sizeof(passphrase)) {
                passphrase[plen] = (char)ch;
                passphrase[plen + 1] = '\0';
            }
        } else if (focus == 4) {
            if (ch == KEY_LEFT || ch == KEY_UP) focus = 3;
            else if (ch == KEY_RIGHT) focus = 5;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 5) {
            if (ch == KEY_LEFT) focus = 4;
            else if (ch == KEY_UP) focus = 3;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                break;
            }
        }
    }

    if (!confirmed) {
        memset(passphrase, 0, sizeof(passphrase));
        gt_keyring_free(&pub_ring);
        gt_keyring_free(&sec_ring);
        ui_status_set(UI_STATUS_INFO, "Encryption cancelled.");
        return;
    }

    const char *recipients[MAX_CRYPTO_KEYS];
    int rec_count = 0;
    if (!symmetric_mode) {
        for (int i = 0; i < enc_count && rec_count < MAX_CRYPTO_KEYS; i++) {
            if (enc_keys[i]->is_selected) {
                recipients[rec_count++] = enc_keys[i]->fingerprint[0]
                                          ? enc_keys[i]->fingerprint
                                          : enc_keys[i]->key_id;
            }
        }
        if (rec_count == 0 && cursor_idx >= 0 && cursor_idx < enc_count) {
            gt_key_t *cur = enc_keys[cursor_idx];
            recipients[rec_count++] = cur->fingerprint[0] ? cur->fingerprint : cur->key_id;
        }
    }

    const char *signer_fpr = NULL;
    if (signer_idx >= 0 && signer_idx < sign_count) {
        gt_key_t *sk = sign_keys[signer_idx];
        signer_fpr = sk->fingerprint[0] ? sk->fingerprint : sk->key_id;
    }

    size_t plain_len = 0;
    char *plain = gt_editor_get_text(&plain_len);
    char *armored = NULL;
    char cmd_str[1024] = {0};
    char err_str[2048] = {0};

    bool ok = false;
    if (plain) {
        ok = gt_ops_encrypt_buffer(plain, plain_len,
                                   symmetric_mode ? NULL : recipients,
                                   symmetric_mode ? 0 : rec_count,
                                   signer_fpr, passphrase,
                                   &armored,
                                   cmd_str, sizeof(cmd_str),
                                   err_str, sizeof(err_str));
    }

    memset(passphrase, 0, sizeof(passphrase));
    free(plain);
    gt_keyring_free(&pub_ring);
    gt_keyring_free(&sec_ring);

    if (ok && armored) {
        gt_editor_set_text(armored, strlen(armored));
        free(armored);
        if (symmetric_mode) {
            ui_status_set(UI_STATUS_SUCCESS,
                          "Encrypted symmetrically (--symmetric). Ctrl+S to Save, Ctrl+C to Copy.");
        } else {
            ui_status_set(UI_STATUS_SUCCESS,
                          "Encrypted%s to %d recipient(s). Ctrl+S to Save .asc, Ctrl+C to Copy.",
                          signer_fpr ? " & signed" : "", rec_count);
        }
    } else {
        free(armored);
        ui_status_set(UI_STATUS_ERROR, "Encryption failed (see full GPG error report).");
        ui_show_result_modal(" Encryption Failed ", false,
                             "GnuPG could not complete encryption:",
                             err_str[0] ? err_str : "Check recipient encryption subkeys or signing passphrase.",
                             cmd_str);
    }
}

/* ==========================================================================
 * 2. Decrypt Message Modal (Aligned Fields, Tab/Shift+Tab, OK/Cancel)
 * ========================================================================== */

void gt_crypto_action_decrypt(void)
{
    size_t ed_len = 0;
    char *ed_text = gt_editor_get_text(&ed_len);

    char *cipher_buf = NULL;
    size_t cipher_len = 0;
    char source_label[256] = "Active Editor Buffer";

    if (ed_text && strstr(ed_text, "-----BEGIN PGP MESSAGE-----") != NULL) {
        cipher_buf = ed_text;
        cipher_len = ed_len;
        ed_text = NULL;
    } else {
        free(ed_text);
        ed_text = NULL;

        char *fpath = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                          "Open Encrypted OpenPGP File (.asc / .gpg)",
                                          "*", "");
        if (!fpath) {
            ui_status_set(UI_STATUS_INFO, "Decryption cancelled.");
            return;
        }
        cipher_buf = read_raw_file(fpath, &cipher_len);
        if (!cipher_buf || cipher_len == 0) {
            ui_status_set(UI_STATUS_ERROR, "Failed to read encrypted file: %s", fpath);
            free(cipher_buf);
            free(fpath);
            return;
        }
        snprintf(source_label, sizeof(source_label), "%s (%zu bytes)", fpath, cipher_len);
        free(fpath);
    }

    int win_w = (COLS > 68) ? 66 : (COLS - 2);
    int win_h = 9;
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 14;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;

    char passphrase[128] = {0};
    int focus = 0; /* 0 = Passphrase, 1 = OK, 2 = Cancel */
    bool confirmed = false;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Decrypt OpenPGP Message ", true);

        ui_draw_field_label(win_y + 2, colon_x, "Source");
        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        char src_fit[160];
        gt_utf8_format_col(source_label, field_w, false, src_fit, sizeof(src_fit));
        mvaddstr(win_y + 2, field_x, src_fit);

        ui_draw_field_label(win_y + 4, colon_x, "Passphrase");
        ui_draw_text_field(win_y + 4, field_x, field_w, passphrase, focus == 0, true);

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
        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                if (mev.y == win_y + 4 && mev.x >= field_x && mev.x < field_x + field_w) {
                    focus = 0;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            size_t plen = strlen(passphrase);
            if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                if (plen > 0) passphrase[plen - 1] = '\0';
            } else if (ch == KEY_DOWN) {
                focus = 1;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                confirmed = true;
                break;
            } else if (ch >= 32 && ch <= 126 && plen + 1 < sizeof(passphrase)) {
                passphrase[plen] = (char)ch;
                passphrase[plen + 1] = '\0';
            }
        } else if (focus == 1) {
            if (ch == KEY_UP) focus = 0;
            else if (ch == KEY_RIGHT) focus = 2;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 2) {
            if (ch == KEY_LEFT) focus = 1;
            else if (ch == KEY_UP) focus = 0;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                break;
            }
        }
    }

    if (!confirmed) {
        memset(passphrase, 0, sizeof(passphrase));
        free(cipher_buf);
        ui_status_set(UI_STATUS_INFO, "Decryption cancelled.");
        return;
    }

    char *plain = NULL;
    size_t plain_len = 0;
    char sig_summary[256] = {0};
    char cmd_str[1024] = {0};
    char err_str[2048] = {0};

    bool ok = gt_ops_decrypt_buffer(cipher_buf, cipher_len, passphrase,
                                    &plain, &plain_len,
                                    sig_summary, sizeof(sig_summary),
                                    cmd_str, sizeof(cmd_str),
                                    err_str, sizeof(err_str));
    memset(passphrase, 0, sizeof(passphrase));
    free(cipher_buf);

    if (ok && plain) {
        gt_key_view_close();
        gt_editor_open();
        gt_editor_set_text(plain, plain_len);
        free(plain);

        if (sig_summary[0] != '\0') {
            ui_status_set(UI_STATUS_SUCCESS, "Decrypted (%zu bytes) | %s",
                          plain_len, sig_summary);
        } else {
            ui_status_set(UI_STATUS_SUCCESS,
                          "Decrypted %zu bytes into Markdown editor. Ctrl+S to Save, Ctrl+C to Copy.",
                          plain_len);
        }
    } else {
        free(plain);
        ui_status_set(UI_STATUS_ERROR, "Decryption failed (see full GPG error report).");
        ui_show_result_modal(" Decryption Failed ", false,
                             "GnuPG could not decrypt the message:",
                             err_str[0] ? err_str : "Wrong passphrase or missing secret key.",
                             cmd_str);
    }
}

/* ==========================================================================
 * 3. Sign Message Modal (Aligned Fields, Tab/Shift+Tab, OK/Cancel)
 * ========================================================================== */

void gt_crypto_action_sign(void)
{
    gt_key_view_close();
    gt_editor_open();

    if (gt_editor_is_empty()) {
        char *fpath = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                          "Editor Empty: Choose File to Sign (or Cancel to Type)",
                                          "*", "");
        if (!fpath) {
            ui_status_set(UI_STATUS_INFO,
                          "Type your message in the editor first, then press Ctrl+B to Sign.");
            return;
        }
        if (!gt_editor_load_file(fpath)) {
            ui_status_set(UI_STATUS_ERROR, "Could not load file: %s", fpath);
            free(fpath);
            return;
        }
        free(fpath);
    }

    gt_keyring_t sec_ring;
    gt_keyring_init(&sec_ring);
    gt_ops_list_keys(&sec_ring, true, NULL, NULL, 0);

    gt_key_t *sign_keys[MAX_CRYPTO_KEYS];
    int sign_count = 0;
    for (gt_key_t *sk = sec_ring.head; sk; sk = sk->next) {
        if (sk->usable_sign && sign_count < MAX_CRYPTO_KEYS) {
            sign_keys[sign_count++] = sk;
        }
    }

    if (sign_count == 0) {
        gt_keyring_free(&sec_ring);
        ui_status_set(UI_STATUS_WARN, "No usable secret keys in keyring! Create one via Alt+K -> G.");
        ui_show_result_modal(" No Usable Secret Keys Available ", false,
                             "Signing requires a valid, non-expired secret key on your keyring.",
                             "Open Keys -> Generate Keypair (Alt+K -> G) to create one first.",
                             NULL);
        return;
    }

    int cursor_idx = 0;
    int scroll_idx = 0;
    bool clearsign = true;
    int focus = 0; /* 0=KeyList, 1=Format, 2=Passphrase, 3=OK, 4=Cancel */
    char passphrase[128] = {0};
    bool confirmed = false;

    int win_w = (COLS > 74) ? 72 : (COLS - 2);
    int win_h = (LINES > 20) ? 18 : (LINES - 2);
    int win_x = (COLS - win_w) / 2;
    int win_y = (LINES - win_h) / 2;
    int colon_x = win_x + 14;
    int field_x = colon_x + 2;
    int field_w = win_w - (field_x - win_x) - 3;
    int list_rows = win_h - 10;
    if (list_rows < 3) list_rows = 3;

    curs_set(0);
    while (1) {
        ui_draw_framed_box(win_y, win_x, win_h, win_w, " Sign Message with Secret Key ", true);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_LABEL) | A_BOLD);
        mvaddstr(win_y + 1, win_x + 3, "Select Signing Secret Key:");

        for (int r = 0; r < list_rows; r++) {
            int k_idx = scroll_idx + r;
            int ry = win_y + 2 + r;
            gt_key_t *k = (k_idx >= 0 && k_idx < sign_count) ? sign_keys[k_idx] : NULL;

            bool sel = (k_idx == cursor_idx);
            attrset(sel ? ((focus == 0 ? COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL)
                                       : COLOR_PAIR(UI_COLOR_PAIR_FIELD_ACT)) | A_BOLD)
                        : COLOR_PAIR(UI_COLOR_PAIR_FIELD_INACT));
            mvhline(ry, win_x + 3, ' ', win_w - 6);
            if (k) {
                char sum[160];
                format_key_summary(k, sum, sizeof(sum));
                char row_str[200];
                snprintf(row_str, sizeof(row_str), " (%c) %s", sel ? 'o' : ' ', sum);
                char fitted[200];
                gt_utf8_format_col(row_str, win_w - 7, false, fitted, sizeof(fitted));
                mvaddstr(ry, win_x + 3, fitted);
            }
        }

        int fmt_y = win_y + 3 + list_rows;
        ui_draw_field_label(fmt_y, colon_x, "Format");
        ui_draw_selector_field(fmt_y, field_x, field_w,
                               clearsign
                               ? "Clearsign (--clearsign, inline readable text)"
                               : "Detached Signature (--armor --detach-sign)",
                               focus == 1);

        int pass_y = fmt_y + 1;
        ui_draw_field_label(pass_y, colon_x, "Passphrase");
        ui_draw_text_field(pass_y, field_x, field_w, passphrase, focus == 2, true);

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
                if (mev.y >= win_y + 2 && mev.y < win_y + 2 + list_rows) {
                    int idx = scroll_idx + (mev.y - (win_y + 2));
                    if (idx >= 0 && idx < sign_count) {
                        cursor_idx = idx;
                        focus = 0;
                    }
                } else if (mev.y == fmt_y) {
                    focus = 1;
                    clearsign = !clearsign;
                } else if (mev.y == pass_y) {
                    focus = 2;
                } else if (mev.y == btn_y) {
                    if (mev.x >= ok_x && mev.x < ok_x + 12) { confirmed = true; break; }
                    if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                }
            }
            continue;
        }

        if (focus == 0) {
            if (ch == KEY_UP && cursor_idx > 0) {
                cursor_idx--;
                if (cursor_idx < scroll_idx) scroll_idx = cursor_idx;
            } else if (ch == KEY_DOWN) {
                if (cursor_idx + 1 < sign_count) {
                    cursor_idx++;
                    if (cursor_idx >= scroll_idx + list_rows) {
                        scroll_idx = cursor_idx - list_rows + 1;
                    }
                } else {
                    focus = 1;
                }
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = 2; /* Move to passphrase field before submitting */
            }
        } else if (focus == 1) {
            if (ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') {
                clearsign = !clearsign;
            } else if (ch == KEY_UP) {
                focus = 0;
            } else if (ch == KEY_DOWN || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
                focus = 2;
            }
        } else if (focus == 2) {
            size_t plen = strlen(passphrase);
            if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                if (plen > 0) passphrase[plen - 1] = '\0';
            } else if (ch == KEY_UP) {
                focus = 1;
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
            if (ch == KEY_UP) focus = 2;
            else if (ch == KEY_RIGHT) focus = 4;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                confirmed = true;
                break;
            }
        } else if (focus == 4) {
            if (ch == KEY_LEFT) focus = 3;
            else if (ch == KEY_UP) focus = 2;
            else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                break;
            }
        }
    }

    if (!confirmed) {
        memset(passphrase, 0, sizeof(passphrase));
        gt_keyring_free(&sec_ring);
        ui_status_set(UI_STATUS_INFO, "Signing cancelled.");
        return;
    }

    gt_key_t *signer = (cursor_idx >= 0 && cursor_idx < sign_count) ? sign_keys[cursor_idx] : NULL;
    const char *signer_fpr = signer ? (signer->fingerprint[0] ? signer->fingerprint : signer->key_id) : NULL;

    size_t plain_len = 0;
    char *plain = gt_editor_get_text(&plain_len);
    char *signed_out = NULL;
    char cmd_str[1024] = {0};
    char err_str[2048] = {0};

    bool ok = false;
    if (plain) {
        ok = gt_ops_sign_buffer(plain, plain_len, signer_fpr, clearsign, passphrase,
                                &signed_out, cmd_str, sizeof(cmd_str),
                                err_str, sizeof(err_str));
    }

    memset(passphrase, 0, sizeof(passphrase));
    free(plain);
    gt_keyring_free(&sec_ring);

    if (ok && signed_out) {
        gt_editor_set_text(signed_out, strlen(signed_out));
        free(signed_out);
        ui_status_set(UI_STATUS_SUCCESS,
                      clearsign
                      ? "Message clearsigned! Ctrl+S to Save .asc, Ctrl+Y to Verify."
                      : "Detached signature generated! Ctrl+S to Save .asc/.sig.");
    } else {
        free(signed_out);
        ui_status_set(UI_STATUS_ERROR, "Signing failed (see full GPG error report).");
        ui_show_result_modal(" Signing Failed ", false,
                             "GnuPG could not sign the message:",
                             err_str[0] ? err_str : "Check secret key passphrase.",
                             cmd_str);
    }
}

/* ==========================================================================
 * 4. Verify Signature Modal (Inline Editor Buffer or Detached Files)
 * ========================================================================== */

void gt_crypto_action_verify(void)
{
    size_t ed_len = 0;
    char *ed_text = gt_editor_get_text(&ed_len);

    bool has_inline_sig = (ed_text &&
                           (strstr(ed_text, "-----BEGIN PGP SIGNED MESSAGE-----") != NULL ||
                            strstr(ed_text, "-----BEGIN PGP MESSAGE-----") != NULL));

    char summary[1024] = {0};
    char cmd_str[1024] = {0};
    bool valid = false;

    if (has_inline_sig) {
        valid = gt_ops_verify_signature(ed_text, ed_len, NULL, NULL,
                                        summary, sizeof(summary),
                                        cmd_str, sizeof(cmd_str));
        free(ed_text);
    } else {
        free(ed_text);

        int win_w = (COLS > 68) ? 66 : (COLS - 2);
        int win_h = 9;
        int win_x = (COLS - win_w) / 2;
        int win_y = (LINES - win_h) / 2;
        int colon_x = win_x + 14;
        int field_x = colon_x + 2;
        int field_w = win_w - (field_x - win_x) - 3;

        int mode = 1;
        int focus = 0; /* 0 = Source Mode, 1 = OK, 2 = Cancel */
        bool ok_pressed = false;

        curs_set(0);
        while (1) {
            ui_draw_framed_box(win_y, win_x, win_h, win_w, " Verify OpenPGP Signature ", true);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
            mvaddstr(win_y + 2, win_x + 3, "Editor buffer has no inline signature. Choose verify mode:");

            ui_draw_field_label(win_y + 4, colon_x, "Verify Mode");
            ui_draw_selector_field(win_y + 4, field_x, field_w,
                                   (mode == 1)
                                   ? "1: Clearsigned / Inline Signed File"
                                   : "2: Detached Signature (.sig/.asc + Data)",
                                   focus == 0);

            int btn_y = win_y + win_h - 2;
            int ok_x = 0, ca_x = 0;
            ui_draw_ok_cancel_buttons(btn_y, win_x, win_w, NULL, NULL,
                                      (focus == 1) ? 0 : ((focus == 2) ? 1 : -1),
                                      &ok_x, &ca_x);
            attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
            refresh();

            int ch = getch();
            if (ch == 27 || ch == 'q') break;
            if (ch == '1') { mode = 1; ok_pressed = true; break; }
            if (ch == '2') { mode = 2; ok_pressed = true; break; }
            if (ch == '\t') { focus = (focus + 1) % 3; continue; }
            if (ch == KEY_BTAB) { focus = (focus + 2) % 3; continue; }
            if (ch == KEY_MOUSE) {
                MEVENT mev;
                if (getmouse(&mev) == OK &&
                    (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                    if (mev.y == win_y + 4 && mev.x >= field_x && mev.x < field_x + field_w) {
                        focus = 0;
                        mode = (mode == 1) ? 2 : 1;
                    } else if (mev.y == btn_y) {
                        if (mev.x >= ok_x && mev.x < ok_x + 12) { ok_pressed = true; break; }
                        if (mev.x >= ca_x && mev.x < ca_x + 12) break;
                    }
                }
                continue;
            }

            if (focus == 0) {
                if (ch == KEY_LEFT || ch == KEY_RIGHT || ch == ' ') mode = (mode == 1) ? 2 : 1;
                else if (ch == KEY_DOWN) focus = 1;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) { ok_pressed = true; break; }
            } else if (focus == 1) {
                if (ch == KEY_UP) focus = 0;
                else if (ch == KEY_RIGHT) focus = 2;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') { ok_pressed = true; break; }
            } else if (focus == 2) {
                if (ch == KEY_LEFT) focus = 1;
                else if (ch == KEY_UP) focus = 0;
                else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') break;
            }
        }

        if (!ok_pressed) {
            ui_status_set(UI_STATUS_INFO, "Verification cancelled.");
            return;
        }

        if (mode == 1) {
            char *signed_path = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                                    "Select Clearsigned / Inline Signed File",
                                                    "*", "");
            if (!signed_path) {
                ui_status_set(UI_STATUS_INFO, "Verification cancelled.");
                return;
            }
            gt_key_view_close();
            gt_editor_open();
            gt_editor_load_file(signed_path);

            valid = gt_ops_verify_signature(NULL, 0, signed_path, NULL,
                                            summary, sizeof(summary),
                                            cmd_str, sizeof(cmd_str));
            free(signed_path);
        } else {
            char *sig_path = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                                 "Step 1/2: Select Detached Signature (.sig / .asc)",
                                                 "*", "");
            if (!sig_path) {
                ui_status_set(UI_STATUS_INFO, "Verification cancelled.");
                return;
            }
            char *data_path = gt_file_dialog_show(GT_FILE_DIALOG_OPEN,
                                                  "Step 2/2: Select Signed Target Data File",
                                                  "*", "");
            if (!data_path) {
                free(sig_path);
                ui_status_set(UI_STATUS_INFO, "Verification cancelled.");
                return;
            }
            valid = gt_ops_verify_signature(NULL, 0, sig_path, data_path,
                                            summary, sizeof(summary),
                                            cmd_str, sizeof(cmd_str));
            free(sig_path);
            free(data_path);
        }
    }

    if (valid) {
        ui_status_set(UI_STATUS_SUCCESS, "Verified: %.100s", summary);
        ui_show_result_modal(" Signature Verification Result ", true,
                             "[ VALID CRYPTOGRAPHIC SIGNATURE ]",
                             summary, cmd_str);
    } else {
        ui_status_set(UI_STATUS_ERROR, "Verification failed (see full details).");
        ui_show_result_modal(" Signature Verification Result ", false,
                             "[ INVALID OR UNVERIFIED SIGNATURE ]",
                             summary, cmd_str);
    }
}
