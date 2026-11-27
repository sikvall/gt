/**
 * @file gpg_ops.c
 * @brief Implementation of the 7 core key management operations.
 *
 * Implements execution wrappers capturing command lines, exit codes, and
 * error details for key generation, import, export, trust, signing,
 * deletion, and revocation.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "gpg/gpg_ops.h"
#include "gpg/gpg_runner.h"
#include "gpg/gpg_parse.h"
#include <stdio.h>
#include <string.h>

/**
 * @brief Helper to copy command line string to output buffer.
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

bool gt_ops_export_key(const char *target, bool is_secret, bool armor,
                       const char *outfile,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!target) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    gt_cmd_build_export(argv, target, is_secret, armor, outfile);

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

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

    const char *argv[GT_CMD_MAX_ARGS];
    char stdin_buf[128];
    gt_cmd_build_trust(argv, stdin_buf, sizeof(stdin_buf), fingerprint, trust);

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, stdin_buf, strlen(stdin_buf), &res);

    /*
     * Build an educational shell pipeline string showing the piped ownertrust
     * record so the user sees how --import-ownertrust receives its input.
     */
    char clean_stdin[128];
    snprintf(clean_stdin, sizeof(clean_stdin), "%s", stdin_buf);
    size_t slen = strlen(clean_stdin);
    if (slen > 0 && clean_stdin[slen - 1] == '\n') {
        clean_stdin[slen - 1] = '\0';
    }

    char pipeline_cmd[GT_GPG_MAX_CMD_LEN + 256];
    snprintf(pipeline_cmd, sizeof(pipeline_cmd), "echo \"%s\" | %s",
             clean_stdin, res.command_str);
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

bool gt_ops_delete_key(const char *fingerprint, bool is_secret,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap)
{
    if (!fingerprint) {
        return false;
    }

    const char *argv[GT_CMD_MAX_ARGS];
    gt_cmd_build_delete_key(argv, fingerprint, is_secret);

    gt_gpg_result_t res;
    bool executed = gt_gpg_run(argv, NULL, 0, &res);
    copy_cmd_and_err(&res, cmd_out, cmd_cap, err_out, err_cap);

    bool success = executed && (res.exit_code == 0);
    gt_gpg_result_free(&res);
    return success;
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
