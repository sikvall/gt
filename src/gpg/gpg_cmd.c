/**
 * @file gpg_cmd.c
 * @brief Implementation of canonical GPG command argument construction.
 *
 * Provides argument formatting and batch control script generation for
 * all core key management operations.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "gpg/gpg_cmd.h"
#include <stdio.h>
#include <string.h>

int gt_cmd_build_gen_key(const char *argv[GT_CMD_MAX_ARGS],
                         char *stdin_buf, size_t stdin_cap,
                         const gt_key_gen_params_t *params)
{
    if (!argv || !stdin_buf || stdin_cap == 0 || !params) {
        return 0;
    }

    const char *algo = (params->algo && params->algo[0]) ? params->algo : "RSA";
    int key_len = (params->key_length > 0) ? params->key_length : 3072;
    const char *expire = (params->expire_date && params->expire_date[0]) ? params->expire_date : "1y";

    /* Format GPG batch generation parameter file for standard input */
    int written = snprintf(stdin_buf, stdin_cap,
             "Key-Type: %s\n"
             "Key-Length: %d\n"
             "Subkey-Type: %s\n"
             "Subkey-Length: %d\n"
             "Name-Real: %s\n"
             "%s%s%s"
             "%s%s%s"
             "Expire-Date: %s\n"
             "%s"
             "%%commit\n",
             algo, key_len,
             algo, key_len,
             params->name ? params->name : "User",
             (params->email && params->email[0]) ? "Name-Email: " : "",
             (params->email && params->email[0]) ? params->email : "",
             (params->email && params->email[0]) ? "\n" : "",
             (params->comment && params->comment[0]) ? "Name-Comment: " : "",
             (params->comment && params->comment[0]) ? params->comment : "",
             (params->comment && params->comment[0]) ? "\n" : "",
             expire,
             (params->passphrase && params->passphrase[0]) ? "" : "%no-protection\n");

    if (written < 0 || (size_t)written >= stdin_cap) {
        return 0;
    }

    /* If passphrase provided, append Passphrase directive */
    if (params->passphrase && params->passphrase[0]) {
        char pass_line[256];
        snprintf(pass_line, sizeof(pass_line), "Passphrase: %s\n", params->passphrase);
        strncat(stdin_buf, pass_line, stdin_cap - strlen(stdin_buf) - 1);
    }

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--gen-key";
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_import(const char *argv[GT_CMD_MAX_ARGS], const char *filepath)
{
    if (!argv || !filepath) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--import";
    argv[argc++] = filepath;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_export(const char *argv[GT_CMD_MAX_ARGS],
                        const char *target, bool is_secret,
                        bool armor, const char *outfile)
{
    if (!argv || !target) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (armor) {
        argv[argc++] = "--armor";
    }

    if (outfile && outfile[0]) {
        argv[argc++] = "--output";
        argv[argc++] = outfile;
    }

    if (is_secret) {
        argv[argc++] = "--export-secret-keys";
    } else {
        argv[argc++] = "--export";
    }

    argv[argc++] = target;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_trust(const char *argv[GT_CMD_MAX_ARGS],
                       char *stdin_buf, size_t stdin_cap,
                       const char *fingerprint, gt_trust_level_t trust)
{
    if (!argv || !stdin_buf || stdin_cap == 0 || !fingerprint) {
        return 0;
    }

    /* Convert trust enum to GPG import-ownertrust digit code (1..5) */
    int trust_num = 1;
    switch (trust) {
        case GT_TRUST_UNDEFINED: trust_num = 1; break;
        case GT_TRUST_NEVER:     trust_num = 2; break;
        case GT_TRUST_MARGINAL:  trust_num = 3; break;
        case GT_TRUST_FULL:      trust_num = 4; break;
        case GT_TRUST_ULTIMATE:  trust_num = 5; break;
        default:                 trust_num = 1; break;
    }

    /* Format: <FINGERPRINT>:<TRUST_VAL>:\n */
    snprintf(stdin_buf, stdin_cap, "%s:%d:\n", fingerprint, trust_num);

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--import-ownertrust";
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_sign_key(const char *argv[GT_CMD_MAX_ARGS],
                          const char *signer_fpr, const char *target_fpr,
                          bool local_only)
{
    if (!argv || !target_fpr) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (signer_fpr && signer_fpr[0]) {
        argv[argc++] = "--default-key";
        argv[argc++] = signer_fpr;
    }

    if (local_only) {
        argv[argc++] = "--quick-lsign-key";
    } else {
        argv[argc++] = "--quick-sign-key";
    }

    argv[argc++] = target_fpr;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_delete_key(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, bool is_secret)
{
    if (!argv || !fingerprint) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (is_secret) {
        argv[argc++] = "--delete-secret-keys";
    } else {
        argv[argc++] = "--delete-keys";
    }

    argv[argc++] = fingerprint;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_revoke(const char *argv[GT_CMD_MAX_ARGS],
                        char *stdin_buf, size_t stdin_cap,
                        const char *fingerprint, const char *outfile,
                        int reason_code, const char *description)
{
    if (!argv || !stdin_buf || stdin_cap == 0 || !fingerprint || !outfile) {
        return 0;
    }

    /*
     * gen-revoke prompts interactively:
     * 1. Create a revocation certificate for this key? (y/N) -> y
     * 2. Reason for revocation: 0=No reason, 1=Compromised, 2=Superseded, 3=No longer used
     * 3. Enter optional description -> description \n \n
     * 4. Is this okay? (y/N) -> y
     */
    snprintf(stdin_buf, stdin_cap, "y\n%d\n%s\n\ny\n",
             reason_code,
             (description && description[0]) ? description : "");

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--yes";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--command-fd";
    argv[argc++] = "0";
    argv[argc++] = "--output";
    argv[argc++] = outfile;
    argv[argc++] = "--gen-revoke";
    argv[argc++] = fingerprint;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_list_keys(const char *argv[GT_CMD_MAX_ARGS],
                           bool secret_keys, const char *query)
{
    if (!argv) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = "gpg";
    argv[argc++] = "--batch";
    argv[argc++] = "--with-colons";
    argv[argc++] = "--fixed-list-mode";
    argv[argc++] = "--fingerprint";

    if (secret_keys) {
        argv[argc++] = "--list-secret-keys";
    } else {
        argv[argc++] = "--list-keys";
    }

    if (query && query[0]) {
        argv[argc++] = query;
    }

    argv[argc] = NULL;

    return argc;
}
