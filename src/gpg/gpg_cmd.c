/**
 * @file gpg_cmd.c
 * @brief Implementation of canonical GPG command argument construction.
 *
 * Provides argument formatting and batch control script generation for
 * single-key and multi-key export, deletion, trust updates, key information
 * updates (UIDs, expiration, subkeys), signing, and revocation.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "gpg/gpg_cmd.h"
#include "gpg/gpg_runner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char s_gpg_binary[512] = "";

void gt_gpg_set_binary(const char *path)
{
    if (!path || path[0] == '\0') {
        s_gpg_binary[0] = '\0';
        return;
    }
    snprintf(s_gpg_binary, sizeof(s_gpg_binary), "%s", path);
}

const char *gt_gpg_get_binary(void)
{
    if (s_gpg_binary[0] != '\0') {
        return s_gpg_binary;
    }
    const char *env = getenv("GT_GPG_BIN");
    if (env && env[0] != '\0') {
        return env;
    }
    return "gpg";
}

/**
 * @brief Convert gt_trust_level_t enum to GPG ownertrust digit (1..5).
 */
static int trust_to_gpg_digit(gt_trust_level_t trust)
{
    switch (trust) {
        case GT_TRUST_UNDEFINED: return 1;
        case GT_TRUST_NEVER:     return 2;
        case GT_TRUST_MARGINAL:  return 3;
        case GT_TRUST_FULL:      return 4;
        case GT_TRUST_ULTIMATE:  return 5;
        default:                 return 1;
    }
}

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

    /* Format GPG batch generation parameter file (supports both RSA and Ed25519/Cv25519) */
    bool is_ecc = (strcmp(algo, "ED25519") == 0 || strcmp(algo, "ed25519") == 0 ||
                   strcmp(algo, "ECC") == 0);
    int written = 0;

    bool has_pass = (params->passphrase && params->passphrase[0] != '\0');
    char pass_directive[300];
    if (has_pass) {
        snprintf(pass_directive, sizeof(pass_directive), "Passphrase: %s\n", params->passphrase);
    } else {
        snprintf(pass_directive, sizeof(pass_directive), "%%no-protection\n");
    }

    if (is_ecc) {
        written = snprintf(stdin_buf, stdin_cap,
                 "Key-Type: EDDSA\n"
                 "Key-Curve: ed25519\n"
                 "Key-Usage: sign\n"
                 "Subkey-Type: ECDH\n"
                 "Subkey-Curve: cv25519\n"
                 "Subkey-Usage: encrypt\n"
                 "Name-Real: %s\n"
                 "%s%s%s"
                 "%s%s%s"
                 "Expire-Date: %s\n"
                 "%s"
                 "%%commit\n",
                 params->name ? params->name : "User",
                 (params->email && params->email[0]) ? "Name-Email: " : "",
                 (params->email && params->email[0]) ? params->email : "",
                 (params->email && params->email[0]) ? "\n" : "",
                 (params->comment && params->comment[0]) ? "Name-Comment: " : "",
                 (params->comment && params->comment[0]) ? params->comment : "",
                 (params->comment && params->comment[0]) ? "\n" : "",
                 expire,
                 pass_directive);
    } else {
        written = snprintf(stdin_buf, stdin_cap,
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
                 pass_directive);
    }
    gt_secure_zero(pass_directive, sizeof(pass_directive));

    if (written < 0 || (size_t)written >= stdin_cap) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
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
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--import";
    argv[argc++] = filepath;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_export_keys(const char *argv[GT_CMD_MAX_ARGS],
                             const char *const targets[], int target_count,
                             bool is_secret, bool armor, const char *outfile)
{
    if (!argv || !targets || target_count <= 0) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (is_secret) {
        argv[argc++] = "--pinentry-mode";
        argv[argc++] = "loopback";
        argv[argc++] = "--passphrase";
        argv[argc++] = "";
    }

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

    for (int i = 0; i < target_count && argc + 1 < GT_CMD_MAX_ARGS; i++) {
        if (targets[i] && targets[i][0] != '\0') {
            argv[argc++] = targets[i];
        }
    }

    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_export_secret_keys(const char *argv[GT_CMD_MAX_ARGS],
                                    const char *const targets[], int target_count,
                                    bool armor, const char *passphrase,
                                    const char *outfile)
{
    if (!argv || !targets || target_count <= 0) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";

    if (armor) {
        argv[argc++] = "--armor";
    }
    if (outfile && outfile[0]) {
        argv[argc++] = "--output";
        argv[argc++] = outfile;
    }
    argv[argc++] = "--export-secret-keys";

    for (int i = 0; i < target_count && argc + 1 < GT_CMD_MAX_ARGS; i++) {
        if (targets[i] && targets[i][0] != '\0') {
            argv[argc++] = targets[i];
        }
    }

    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_export(const char *argv[GT_CMD_MAX_ARGS],
                        const char *target, bool is_secret,
                        bool armor, const char *outfile)
{
    if (!target) {
        return 0;
    }
    const char *single[1] = { target };
    return gt_cmd_build_export_keys(argv, single, 1, is_secret, armor, outfile);
}

int gt_cmd_build_trust_batch(const char *argv[GT_CMD_MAX_ARGS],
                             char *stdin_buf, size_t stdin_cap,
                             const char *const fingerprints[], int count,
                             gt_trust_level_t trust)
{
    if (!argv || !stdin_buf || stdin_cap == 0 || !fingerprints || count <= 0) {
        return 0;
    }

    int trust_num = trust_to_gpg_digit(trust);
    stdin_buf[0] = '\0';
    size_t offset = 0;

    for (int i = 0; i < count; i++) {
        if (!fingerprints[i] || fingerprints[i][0] == '\0') {
            continue;
        }
        int n = snprintf(stdin_buf + offset, stdin_cap - offset,
                         "%s:%d:\n", fingerprints[i], trust_num);
        if (n < 0 || (size_t)n >= stdin_cap - offset) {
            break;
        }
        offset += (size_t)n;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--import-ownertrust";
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_trust(const char *argv[GT_CMD_MAX_ARGS],
                       char *stdin_buf, size_t stdin_cap,
                       const char *fingerprint, gt_trust_level_t trust)
{
    if (!fingerprint) {
        return 0;
    }
    const char *single[1] = { fingerprint };
    return gt_cmd_build_trust_batch(argv, stdin_buf, stdin_cap, single, 1, trust);
}

int gt_cmd_build_sign_key(const char *argv[GT_CMD_MAX_ARGS],
                          const char *signer_fpr, const char *target_fpr,
                          bool local_only)
{
    if (!argv || !target_fpr) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (signer_fpr && signer_fpr[0] != '\0') {
        argv[argc++] = "--local-user";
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

int gt_cmd_build_delete_keys(const char *argv[GT_CMD_MAX_ARGS],
                             const char *const fingerprints[], int count,
                             bool is_secret)
{
    if (!argv || !fingerprints || count <= 0) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";

    if (is_secret) {
        argv[argc++] = "--pinentry-mode";
        argv[argc++] = "loopback";
        argv[argc++] = "--passphrase";
        argv[argc++] = "";
    }

    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = is_secret ? "--delete-secret-keys" : "--delete-keys";

    for (int i = 0; i < count && argc + 1 < GT_CMD_MAX_ARGS; i++) {
        if (fingerprints[i] && fingerprints[i][0] != '\0') {
            argv[argc++] = fingerprints[i];
        }
    }

    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_delete_key(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, bool is_secret)
{
    if (!fingerprint) {
        return 0;
    }
    const char *single[1] = { fingerprint };
    return gt_cmd_build_delete_keys(argv, single, 1, is_secret);
}

int gt_cmd_build_add_uid(const char *argv[GT_CMD_MAX_ARGS],
                         const char *fingerprint, const char *uid_str,
                         const char *passphrase)
{
    if (!argv || !fingerprint || !uid_str || uid_str[0] == '\0') {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--quick-add-uid";
    argv[argc++] = fingerprint;
    argv[argc++] = uid_str;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_set_primary_uid(const char *argv[GT_CMD_MAX_ARGS],
                                 const char *fingerprint, const char *uid_str,
                                 const char *passphrase)
{
    if (!argv || !fingerprint || !uid_str || uid_str[0] == '\0') {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--quick-set-primary-uid";
    argv[argc++] = fingerprint;
    argv[argc++] = uid_str;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_revoke_uid(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, const char *uid_str,
                            const char *passphrase)
{
    if (!argv || !fingerprint || !uid_str || uid_str[0] == '\0') {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--quick-revoke-uid";
    argv[argc++] = fingerprint;
    argv[argc++] = uid_str;
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_set_expire(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, const char *expire_date,
                            const char *subkey_glob, const char *passphrase)
{
    if (!argv || !fingerprint || !expire_date || expire_date[0] == '\0') {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--quick-set-expire";
    argv[argc++] = fingerprint;
    argv[argc++] = expire_date;
    if (subkey_glob && subkey_glob[0] != '\0') {
        argv[argc++] = subkey_glob;
    }
    argv[argc] = NULL;

    return argc;
}

int gt_cmd_build_add_subkey(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, const char *algo,
                            const char *usage, const char *expire_date,
                            const char *passphrase)
{
    if (!argv || !fingerprint) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--quick-add-key";
    argv[argc++] = fingerprint;
    argv[argc++] = (algo && algo[0]) ? algo : "rsa3072";
    argv[argc++] = (usage && usage[0]) ? usage : "encr";
    argv[argc++] = (expire_date && expire_date[0]) ? expire_date : "1y";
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

    snprintf(stdin_buf, stdin_cap, "y\n%d\n%s\n\ny\n",
             reason_code,
             (description && description[0]) ? description : "");

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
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
    argv[argc++] = gt_gpg_get_binary();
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

int gt_cmd_build_encrypt(const char *argv[GT_CMD_MAX_ARGS],
                         const char *const recipients[], int recipient_count,
                         bool armor, const char *signer_fpr,
                         const char *passphrase, const char *infile,
                         const char *outfile)
{
    if (!argv) {
        return 0;
    }
    if (recipient_count > 0 && !recipients) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (recipient_count == 0 || (signer_fpr && signer_fpr[0] != '\0')) {
        argv[argc++] = "--pinentry-mode";
        argv[argc++] = "loopback";
        argv[argc++] = "--passphrase";
        argv[argc++] = passphrase ? passphrase : "";
    }

    if (armor) {
        argv[argc++] = "--armor";
    }

    if (outfile && outfile[0] != '\0') {
        argv[argc++] = "--output";
        argv[argc++] = outfile;
    }

    if (signer_fpr && signer_fpr[0] != '\0') {
        argv[argc++] = "--local-user";
        argv[argc++] = signer_fpr;
        argv[argc++] = "--sign";
    }

    if (recipient_count > 0) {
        argv[argc++] = "--trust-model";
        argv[argc++] = "always";
        argv[argc++] = "--encrypt";
        for (int i = 0; i < recipient_count && argc + 2 < GT_CMD_MAX_ARGS; i++) {
            if (recipients[i] && recipients[i][0] != '\0') {
                argv[argc++] = "-r";
                argv[argc++] = recipients[i];
            }
        }
    } else {
        argv[argc++] = "--symmetric";
    }

    if (infile && infile[0] != '\0' && argc < GT_CMD_MAX_ARGS - 1) {
        argv[argc++] = infile;
    }

    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_sign_file(const char *argv[GT_CMD_MAX_ARGS],
                           const char *signer_fpr, bool clearsign, bool armor,
                           const char *passphrase, const char *infile,
                           const char *outfile)
{
    if (!argv || !infile || infile[0] == '\0') {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (signer_fpr && signer_fpr[0] != '\0') {
        argv[argc++] = "--local-user";
        argv[argc++] = signer_fpr;
    }

    if (outfile && outfile[0] != '\0') {
        argv[argc++] = "--output";
        argv[argc++] = outfile;
    }

    if (clearsign) {
        argv[argc++] = "--clearsign";
    } else {
        if (armor) {
            argv[argc++] = "--armor";
        }
        argv[argc++] = "--detach-sign";
    }

    argv[argc++] = infile;
    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_decrypt(const char *argv[GT_CMD_MAX_ARGS],
                         const char *passphrase,
                         const char *infile, const char *outfile)
{
    if (!argv) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (outfile && outfile[0] != '\0') {
        argv[argc++] = "--output";
        argv[argc++] = outfile;
    }

    argv[argc++] = "--decrypt";

    if (infile && infile[0] != '\0') {
        argv[argc++] = infile;
    }

    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_sign_msg(const char *argv[GT_CMD_MAX_ARGS],
                          const char *signer_fpr, bool clearsign,
                          const char *passphrase, const char *outfile)
{
    if (!argv) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--yes";
    argv[argc++] = "--pinentry-mode";
    argv[argc++] = "loopback";
    argv[argc++] = "--passphrase";
    argv[argc++] = passphrase ? passphrase : "";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";

    if (signer_fpr && signer_fpr[0] != '\0') {
        argv[argc++] = "--local-user";
        argv[argc++] = signer_fpr;
    }

    if (outfile && outfile[0] != '\0') {
        argv[argc++] = "--output";
        argv[argc++] = outfile;
    }

    if (clearsign) {
        argv[argc++] = "--clearsign";
    } else {
        argv[argc++] = "--armor";
        argv[argc++] = "--detach-sign";
    }

    argv[argc] = NULL;
    return argc;
}

int gt_cmd_build_verify_msg(const char *argv[GT_CMD_MAX_ARGS],
                            const char *sig_file, const char *data_file)
{
    if (!argv) {
        return 0;
    }

    int argc = 0;
    argv[argc++] = gt_gpg_get_binary();
    argv[argc++] = "--batch";
    argv[argc++] = "--status-fd";
    argv[argc++] = "3";
    argv[argc++] = "--verify";

    if (sig_file && sig_file[0] != '\0') {
        argv[argc++] = sig_file;
        if (data_file && data_file[0] != '\0') {
            argv[argc++] = data_file;
        }
    }

    argv[argc] = NULL;
    return argc;
}
