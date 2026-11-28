/**
 * @file gpg_ops.c
 * @brief Implementation of key management and message cryptographic operations.
 *
 * Coordinates GPG command builders and subprocess pipe execution for creating,
 * importing, batch exporting, batch deleting, trust management, signing,
 * revoking, updating key metadata (UIDs, expiration dates, and subkeys), and
 * message encryption, decryption, signing, and verification.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "gpg/gpg_ops.h"
#include "gpg/gpg_runner.h"
#include "gpg/gpg_parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Helper to copy command line string and error buffer to caller outputs.
 */
static void copy_cmd_and_err(const gt_gpg_result_t *res,
                             char *cmd_out, size_t cmd_cap,
                             char *err_out, size_t err_cap)
{
    if (cmd_out && cmd_cap > 0) {
        snprintf(cmd_out, cmd_cap, "%s", res->command_str);
    }
    if (err_out && err_cap > 0) {
        if (res->stderr_buf && res->stderr_buf[0]) {
            snprintf(err_out, err_cap, "%s", res->stderr_buf);
        } else {
            err_out[0] = '\0';
        }
    }
}

bool gt_ops_list_keys(gt_keyring_t *keyring, bool secret_keys,
                      const char *query, char *cmd_out, size_t cmd_cap)
{
    if (!keyring) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    gt_cmd_build_list_keys(argv, secret_keys, query);

    gt_gpg_result_t res;
    if (!gt_gpg_run(argv, NULL, 0, &res)) {
        return false;
    }

    if (cmd_out && cmd_cap > 0) {
        snprintf(cmd_out, cmd_cap, "%s", res.command_str);
    }

    bool ok = false;
    if (res.exit_code == 0 && res.stdout_buf) {
        ok = gt_gpg_parse_colons(res.stdout_buf, keyring);
    }

    gt_gpg_result_free(&res);
    return ok;
}

bool gt_ops_create_key(const gt_key_gen_params_t *params,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!params) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    char stdin_buf[1024];
    int argc = gt_cmd_build_gen_key(argv, stdin_buf, sizeof(stdin_buf), params);
    if (argc == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, stdin_buf, strlen(stdin_buf), &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_import_key(const char *filepath,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!filepath) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    gt_cmd_build_import(argv, filepath);

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_export_keys(const char *const targets[], int target_count,
                        bool is_secret, bool armor, const char *outfile,
                        char *cmd_out, size_t cmd_cap,
                        char *err_out, size_t err_cap)
{
    if (!targets || target_count <= 0) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_export_keys(argv, targets, target_count, is_secret, armor, outfile) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_export_key(const char *target, bool is_secret, bool armor,
                       const char *outfile,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!target) {
        return false;
    }
    const char *single[1] = { target };
    return gt_ops_export_keys(single, 1, is_secret, armor, outfile,
                              cmd_out, cmd_cap, err_out, err_cap);
}

bool gt_ops_export_secret_keys(const char *const targets[], int target_count,
                               bool armor, const char *passphrase,
                               const char *outfile,
                               char *cmd_out, size_t cmd_cap,
                               char *err_out, size_t err_cap)
{
    if (!targets || target_count <= 0 || !outfile) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_export_secret_keys(argv, targets, target_count,
                                        armor, passphrase, outfile) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_set_trust_batch(const char *const fingerprints[], int count,
                            gt_trust_level_t trust,
                            char *cmd_out, size_t cmd_cap,
                            char *err_out, size_t err_cap)
{
    if (!fingerprints || count <= 0) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    char stdin_buf[4096];
    if (gt_cmd_build_trust_batch(argv, stdin_buf, sizeof(stdin_buf),
                                 fingerprints, count, trust) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, stdin_buf, strlen(stdin_buf), &res);

    /*
     * Build an educational shell pipeline string showing the piped ownertrust
     * record(s) so the user sees how --import-ownertrust receives its input.
     */
    char clean_stdin[512];
    size_t d = 0;
    for (size_t s = 0; stdin_buf[s] != '\0' && d + 3 < sizeof(clean_stdin); s++) {
        if (stdin_buf[s] == '\n') {
            if (stdin_buf[s + 1] != '\0') {
                clean_stdin[d++] = '\\';
                clean_stdin[d++] = 'n';
            }
        } else {
            clean_stdin[d++] = stdin_buf[s];
        }
    }
    clean_stdin[d] = '\0';

    char pipeline_cmd[GT_GPG_MAX_CMD_LEN + 600];
    if (count == 1) {
        snprintf(pipeline_cmd, sizeof(pipeline_cmd), "echo \"%s\" | %s",
                 clean_stdin, res.command_str);
    } else {
        snprintf(pipeline_cmd, sizeof(pipeline_cmd), "printf \"%s\\n\" | %s",
                 clean_stdin, res.command_str);
    }
    gt_gpg_notify_cmd(pipeline_cmd);

    if (cmd_out && cmd_cap > 0) {
        snprintf(cmd_out, cmd_cap, "%s", pipeline_cmd);
    }
    if (err_out && err_cap > 0) {
        snprintf(err_out, err_cap, "%s",
                 (res.stderr_buf && res.stderr_buf[0]) ? res.stderr_buf : "");
    }

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_set_trust(const char *fingerprint, gt_trust_level_t trust,
                      char *cmd_out, size_t cmd_cap,
                      char *err_out, size_t err_cap)
{
    if (!fingerprint) {
        return false;
    }
    const char *single[1] = { fingerprint };
    return gt_ops_set_trust_batch(single, 1, trust, cmd_out, cmd_cap, err_out, err_cap);
}

bool gt_ops_sign_key(const char *signer_fpr, const char *target_fpr,
                     bool local_only,
                     char *cmd_out, size_t cmd_cap,
                     char *err_out, size_t err_cap)
{
    if (!target_fpr) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    gt_cmd_build_sign_key(argv, signer_fpr, target_fpr, local_only);

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_delete_keys(const char *const fingerprints[], int count,
                        bool is_secret, bool delete_both,
                        char *cmd_out, size_t cmd_cap,
                        char *err_out, size_t err_cap)
{
    if (!fingerprints || count <= 0) {
        return false;
    }

    /*
     * When delete_both is requested, remove any secret keys first (ignoring
     * individual errors for keys that are public-only) so that the subsequent
     * batch --delete-keys succeeds across mixed owned & imported selections.
     */
    if (delete_both) {
        for (int i = 0; i < count; i++) {
            if (!fingerprints[i] || fingerprints[i][0] == '\0') continue;
            const char *sec_argv[GT_CMD_MAX_ARGS];
            gt_cmd_build_delete_key(sec_argv, fingerprints[i], true);
            gt_gpg_result_t sec_res;
            if (gt_gpg_run(sec_argv, NULL, 0, &sec_res)) {
                gt_gpg_result_free(&sec_res);
            }
        }
    }

    const char *argv[GT_CMD_MAX_ARGS];
    bool target_secret = is_secret && !delete_both;
    if (gt_cmd_build_delete_keys(argv, fingerprints, count, target_secret) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_delete_key(const char *fingerprint, bool is_secret,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!fingerprint) {
        return false;
    }
    const char *single[1] = { fingerprint };
    return gt_ops_delete_keys(single, 1, is_secret, false,
                              cmd_out, cmd_cap, err_out, err_cap);
}

bool gt_ops_revoke_key(const char *fingerprint, const char *outfile,
                       int reason_code, const char *description,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!fingerprint || !outfile) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    char stdin_buf[512];
    gt_cmd_build_revoke(argv, stdin_buf, sizeof(stdin_buf), fingerprint, outfile, reason_code, description);

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, stdin_buf, strlen(stdin_buf), &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_add_uid(const char *fingerprint, const char *name,
                    const char *email, const char *comment,
                    bool set_primary, const char *passphrase,
                    char *cmd_out, size_t cmd_cap,
                    char *err_out, size_t err_cap)
{
    if (!fingerprint || !name || name[0] == '\0') {
        return false;
    }

    /* Construct canonical OpenPGP User ID: "Name (Comment) <email>" */
    char uid_str[GT_KEY_MAX_STR_LEN * 2];
    bool has_comment = (comment && comment[0] != '\0');
    bool has_email   = (email && email[0] != '\0');

    if (has_comment && has_email) {
        snprintf(uid_str, sizeof(uid_str), "%s (%s) <%s>", name, comment, email);
    } else if (has_email) {
        snprintf(uid_str, sizeof(uid_str), "%s <%s>", name, email);
    } else if (has_comment) {
        snprintf(uid_str, sizeof(uid_str), "%s (%s)", name, comment);
    } else {
        snprintf(uid_str, sizeof(uid_str), "%s", name);
    }

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_add_uid(argv, fingerprint, uid_str, passphrase) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);
    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);

    if (!success) {
        return false;
    }

    if (set_primary) {
        const char *p_argv[GT_CMD_MAX_ARGS];
        gt_cmd_build_set_primary_uid(p_argv, fingerprint, uid_str, passphrase);
        gt_gpg_result_t p_res;
        bool p_exec = gt_gpg_run(p_argv, NULL, 0, &p_res);
        copy_cmd_and_err(&p_res, cmd_out, cmd_cap, err_out, err_cap);
        success = p_exec && (p_res.exit_code == 0);
        gt_gpg_result_free(&p_res);
    }

    return success;
}

bool gt_ops_revoke_uid(const char *fingerprint, const char *uid_str,
                       const char *passphrase,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!fingerprint || !uid_str || uid_str[0] == '\0') {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_revoke_uid(argv, fingerprint, uid_str, passphrase) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_set_expire(const char *fingerprint, const char *expire_date,
                       bool include_subkeys, const char *passphrase,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!fingerprint || !expire_date || expire_date[0] == '\0') {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_set_expire(argv, fingerprint, expire_date, NULL, passphrase) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);
    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);

    if (success && include_subkeys) {
        const char *sub_argv[GT_CMD_MAX_ARGS];
        gt_cmd_build_set_expire(sub_argv, fingerprint, expire_date, "*", passphrase);
        gt_gpg_result_t sub_res;
        bool sub_exec = gt_gpg_run(sub_argv, NULL, 0, &sub_res);
        copy_cmd_and_err(&sub_res, cmd_out, cmd_cap, err_out, err_cap);
        success = sub_exec && (sub_res.exit_code == 0);
        gt_gpg_result_free(&sub_res);
    }

    return success;
}

bool gt_ops_add_subkey(const char *fingerprint, const char *algo,
                       const char *usage, const char *expire_date,
                       const char *passphrase,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!fingerprint) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_add_subkey(argv, fingerprint, algo, usage, expire_date, passphrase) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

/**
 * @brief Extract human-readable signature verification summary from GPG status-fd output.
 */
static bool extract_sig_status(const char *status_buf, const char *stderr_buf,
                               char *summary_out, size_t summary_cap)
{
    if (summary_out && summary_cap > 0) {
        summary_out[0] = '\0';
    }

    if (!status_buf) {
        if (summary_out && summary_cap > 0 && stderr_buf) {
            snprintf(summary_out, summary_cap, "%s", stderr_buf);
        }
        return false;
    }

    const char *good = strstr(status_buf, "[GNUPG:] GOODSIG ");
    if (good) {
        const char *info = good + strlen("[GNUPG:] GOODSIG ");
        const char *eol = strchr(info, '\n');
        int len = eol ? (int)(eol - info) : (int)strlen(info);
        if (summary_out && summary_cap > 0) {
            snprintf(summary_out, summary_cap, "GOOD signature from %.*s", len, info);
        }
        return true;
    }

    const char *bad = strstr(status_buf, "[GNUPG:] BADSIG ");
    if (bad) {
        const char *info = bad + strlen("[GNUPG:] BADSIG ");
        const char *eol = strchr(info, '\n');
        int len = eol ? (int)(eol - info) : (int)strlen(info);
        if (summary_out && summary_cap > 0) {
            snprintf(summary_out, summary_cap, "BAD SIGNATURE from %.*s", len, info);
        }
        return false;
    }

    const char *nopub = strstr(status_buf, "[GNUPG:] NO_PUBKEY ");
    if (nopub) {
        const char *info = nopub + strlen("[GNUPG:] NO_PUBKEY ");
        const char *eol = strchr(info, '\n');
        int len = eol ? (int)(eol - info) : (int)strlen(info);
        if (summary_out && summary_cap > 0) {
            snprintf(summary_out, summary_cap, "Cannot verify: missing public key %.*s", len, info);
        }
        return false;
    }

    if (summary_out && summary_cap > 0) {
        if (stderr_buf && stderr_buf[0] != '\0') {
            snprintf(summary_out, summary_cap, "%s", stderr_buf);
        } else {
            snprintf(summary_out, summary_cap, "No valid OpenPGP signature found.");
        }
    }
    return false;
}

bool gt_ops_encrypt_buffer(const char *plaintext, size_t plain_len,
                           const char *const recipients[], int recipient_count,
                           const char *signer_fpr, const char *passphrase,
                           char **out_armored,
                           char *cmd_out, size_t cmd_cap,
                           char *err_out, size_t err_cap)
{
    if (!plaintext || !out_armored) {
        return false;
    }
    *out_armored = NULL;

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_encrypt(argv, recipients, recipient_count, true,
                             signer_fpr, passphrase, NULL, NULL) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, plaintext, plain_len, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0) && res.stdout_buf != NULL;
    if (success) {
        /* Transfer ownership of stdout_buf directly to caller */
        *out_armored = res.stdout_buf;
        res.stdout_buf = NULL;
        res.stdout_len = 0;
    }

    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_decrypt_buffer(const char *ciphertext, size_t cipher_len,
                           const char *passphrase,
                           char **out_plain, size_t *out_plain_len,
                           char *sig_summary, size_t sig_cap,
                           char *cmd_out, size_t cmd_cap,
                           char *err_out, size_t err_cap)
{
    if (!ciphertext || cipher_len == 0 || !out_plain) {
        return false;
    }
    *out_plain = NULL;
    if (out_plain_len) *out_plain_len = 0;
    if (sig_summary && sig_cap > 0) sig_summary[0] = '\0';

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_decrypt(argv, passphrase, NULL, NULL) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, ciphertext, cipher_len, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    if (success) {
        if (res.stdout_buf) {
            *out_plain = res.stdout_buf;
            if (out_plain_len) *out_plain_len = res.stdout_len;
            res.stdout_buf = NULL;
            res.stdout_len = 0;
        } else {
            *out_plain = (char *)calloc(1, 1);
        }

        if (sig_summary && sig_cap > 0 && res.status_buf &&
            (strstr(res.status_buf, "GOODSIG") || strstr(res.status_buf, "BADSIG") ||
             strstr(res.status_buf, "ERRSIG"))) {
            extract_sig_status(res.status_buf, NULL, sig_summary, sig_cap);
        }
    }

    gt_gpg_result_free(&res);
    return success;
}

/**
 * @brief Append raw bytes to a dynamically growing output buffer.
 */
static bool mixed_buf_append(char **buf, size_t *len, size_t *cap,
                             const char *data, size_t n)
{
    if (n == 0) return true;
    if (*len + n + 1 > *cap) {
        size_t new_cap = (*cap == 0) ? 1024 : *cap * 2;
        while (new_cap < *len + n + 1) {
            new_cap *= 2;
        }
        char *grown = (char *)realloc(*buf, new_cap);
        if (!grown) return false;
        *buf = grown;
        *cap = new_cap;
    }
    memcpy(*buf + *len, data, n);
    *len += n;
    (*buf)[*len] = '\0';
    return true;
}

bool gt_ops_decrypt_mixed_buffer(const char *input, size_t input_len,
                                 const char *passphrase,
                                 char **out_text, size_t *out_len,
                                 int *out_blocks,
                                 char *sig_summary, size_t sig_cap,
                                 char *cmd_out, size_t cmd_cap,
                                 char *err_out, size_t err_cap)
{
    if (out_text) *out_text = NULL;
    if (out_len) *out_len = 0;
    if (out_blocks) *out_blocks = 0;
    if (sig_summary && sig_cap > 0) sig_summary[0] = '\0';

    if (!input || input_len == 0 || !out_text) {
        return false;
    }

    static const char BEGIN_TAG[] = "-----BEGIN PGP MESSAGE-----";
    static const char END_TAG[]   = "-----END PGP MESSAGE-----";
    const size_t end_tag_len = sizeof(END_TAG) - 1;

    /* Ensure null-terminated view for strstr scanning */
    char *scan_buf = (char *)malloc(input_len + 1);
    if (!scan_buf) return false;
    memcpy(scan_buf, input, input_len);
    scan_buf[input_len] = '\0';

    char *acc = NULL;
    size_t acc_len = 0;
    size_t acc_cap = 0;
    int blocks = 0;
    size_t pos = 0;
    bool all_ok = true;

    while (pos < input_len) {
        const char *bptr = strstr(scan_buf + pos, BEGIN_TAG);
        if (!bptr) {
            /* Append remaining unencrypted tail verbatim */
            if (!mixed_buf_append(&acc, &acc_len, &acc_cap,
                                  scan_buf + pos, input_len - pos)) {
                all_ok = false;
            }
            break;
        }

        size_t b_off = (size_t)(bptr - scan_buf);
        const char *eptr = strstr(bptr, END_TAG);
        if (!eptr) {
            /* Unterminated PGP block: hand remainder directly to gpg for proper error */
            char *plain = NULL;
            size_t plen = 0;
            bool ok = gt_ops_decrypt_buffer(bptr, input_len - b_off, passphrase,
                                            &plain, &plen,
                                            sig_summary, sig_cap,
                                            cmd_out, cmd_cap,
                                            err_out, err_cap);
            free(plain);
            all_ok = ok;
            break;
        }

        /* Preserve any unencrypted text preceding this PGP block */
        if (b_off > pos) {
            if (!mixed_buf_append(&acc, &acc_len, &acc_cap,
                                  scan_buf + pos, b_off - pos)) {
                all_ok = false;
                break;
            }
        }

        size_t block_end = (size_t)(eptr - scan_buf) + end_tag_len;
        size_t cipher_end = block_end;
        if (cipher_end < input_len && scan_buf[cipher_end] == '\r') cipher_end++;
        if (cipher_end < input_len && scan_buf[cipher_end] == '\n') cipher_end++;

        char *plain = NULL;
        size_t plen = 0;
        char block_sig[256] = {0};
        bool ok = gt_ops_decrypt_buffer(scan_buf + b_off, cipher_end - b_off, passphrase,
                                        &plain, &plen,
                                        block_sig, sizeof(block_sig),
                                        cmd_out, cmd_cap,
                                        err_out, err_cap);
        if (!ok || !plain) {
            free(plain);
            all_ok = false;
            break;
        }

        if (block_sig[0] != '\0' && sig_summary && sig_cap > 0) {
            snprintf(sig_summary, sig_cap, "%s", block_sig);
        }

        if (!mixed_buf_append(&acc, &acc_len, &acc_cap, plain, plen)) {
            free(plain);
            all_ok = false;
            break;
        }

        /*
         * If decrypted plaintext already ends with a newline, consume the
         * armor footer's single trailing newline so we don't double-space
         * surrounding text; otherwise keep it so following lines stay separate.
         */
        bool plain_ends_nl = (plen > 0 && plain[plen - 1] == '\n');
        free(plain);

        blocks++;
        pos = plain_ends_nl ? cipher_end : block_end;
    }

    free(scan_buf);

    if (!all_ok || blocks == 0) {
        free(acc);
        return false;
    }

    if (!acc) {
        acc = strdup("");
        acc_len = 0;
    }
    *out_text = acc;
    if (out_len) *out_len = acc_len;
    if (out_blocks) *out_blocks = blocks;
    return true;
}

bool gt_ops_sign_buffer(const char *plaintext, size_t plain_len,
                        const char *signer_fpr, bool clearsign,
                        const char *passphrase,
                        char **out_signed,
                        char *cmd_out, size_t cmd_cap,
                        char *err_out, size_t err_cap)
{
    if (!plaintext || !out_signed) {
        return false;
    }
    *out_signed = NULL;

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_sign_msg(argv, signer_fpr, clearsign, passphrase, NULL) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, plaintext, plain_len, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0) && res.stdout_buf != NULL;
    if (success) {
        *out_signed = res.stdout_buf;
        res.stdout_buf = NULL;
        res.stdout_len = 0;
    }

    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_verify_signature(const char *signed_buf, size_t signed_len,
                             const char *sig_file, const char *data_file,
                             char *summary_out, size_t summary_cap,
                             char *cmd_out, size_t cmd_cap)
{
    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_verify_msg(argv, sig_file, data_file) == 0) {
        return false;
    }

    const void *in_ptr = (sig_file && sig_file[0] != '\0') ? NULL : signed_buf;
    size_t in_len      = (sig_file && sig_file[0] != '\0') ? 0    : signed_len;

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, in_ptr, in_len, &res);
    if (cmd_out && cmd_cap > 0) {
        snprintf(cmd_out, cmd_cap, "%s", res.command_str);
    }

    bool good = extract_sig_status(res.status_buf, res.stderr_buf, summary_out, summary_cap);
    bool valid = executed && (res.exit_code == 0) && good;

    gt_gpg_result_free(&res);
    return valid;
}

bool gt_ops_encrypt_file(const char *infile, const char *outfile,
                         const char *const recipients[], int recipient_count,
                         bool armor, const char *signer_fpr,
                         const char *passphrase,
                         char *cmd_out, size_t cmd_cap,
                         char *err_out, size_t err_cap)
{
    if (!infile || !outfile) {
        return false;
    }
    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_encrypt(argv, recipients, recipient_count, armor,
                             signer_fpr, passphrase, infile, outfile) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_decrypt_file(const char *infile, const char *outfile,
                         const char *passphrase,
                         char *sig_summary, size_t sig_cap,
                         char *cmd_out, size_t cmd_cap,
                         char *err_out, size_t err_cap)
{
    if (!infile || !outfile) {
        return false;
    }
    if (sig_summary && sig_cap > 0) sig_summary[0] = '\0';

    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_decrypt(argv, passphrase, infile, outfile) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    if (success && sig_summary && sig_cap > 0 && res.status_buf &&
        (strstr(res.status_buf, "GOODSIG") || strstr(res.status_buf, "BADSIG") ||
         strstr(res.status_buf, "ERRSIG"))) {
        extract_sig_status(res.status_buf, NULL, sig_summary, sig_cap);
    }

    gt_gpg_result_free(&res);
    return success;
}

bool gt_ops_sign_file(const char *infile, const char *outfile,
                      const char *signer_fpr, bool clearsign, bool armor,
                      const char *passphrase,
                      char *cmd_out, size_t cmd_cap,
                      char *err_out, size_t err_cap)
{
    if (!infile || !outfile) {
        return false;
    }
    const char *argv[GT_CMD_MAX_ARGS];
    if (gt_cmd_build_sign_file(argv, signer_fpr, clearsign, armor,
                               passphrase, infile, outfile) == 0) {
        return false;
    }

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
}
