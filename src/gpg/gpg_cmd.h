/**
 * @file gpg_cmd.h
 * @brief Canonical GPG command line builder for execution and educational preview.
 *
 * Formats canonical GPG argument lists for key generation, import, export,
 * trust modification, key signing, deletion, revocation, and listings.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_GPG_CMD_H
#define GT_GPG_CMD_H

#include "model/key.h"
#include <stdbool.h>
#include <stddef.h>

/**
 * @def GT_CMD_MAX_ARGS
 * @brief Maximum arguments accommodated in a single GPG execution vector.
 */
#define GT_CMD_MAX_ARGS 32

/**
 * @brief Parameters for creating a new GPG keypair.
 */
typedef struct {
    const char *name;        /**< Real user name */
    const char *email;       /**< Email address */
    const char *comment;     /**< Optional comment */
    const char *algo;        /**< "RSA" or "ED25519" (default: "RSA") */
    int key_length;          /**< Bit length for RSA (e.g. 2048, 3072, 4096) */
    const char *expire_date; /**< "0" for never, "1y", "2y", "30d", or YYYY-MM-DD */
    const char *passphrase;  /**< Optional passphrase (NULL or "" for none) */
} gt_key_gen_params_t;

/**
 * @brief Build argument vector and stdin payload to generate a new key.
 *
 * Constructs batch parameters guaranteeing non-blocking batch generation.
 *
 * @param[out] argv Argument vector buffer (minimum capacity GT_CMD_MAX_ARGS).
 * @param[out] stdin_buf Buffer receiving batch parameter control script.
 * @param[in] stdin_cap Capacity of stdin_buf.
 * @param[in] params Key generation parameters.
 * @return Number of arguments populated into argv.
 */
int gt_cmd_build_gen_key(const char *argv[GT_CMD_MAX_ARGS],
                         char *stdin_buf, size_t stdin_cap,
                         const gt_key_gen_params_t *params);

/**
 * @brief Build argument vector to import keys from a file.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] filepath Path to keyring, armored ASCII, or binary key file.
 * @return Number of arguments populated.
 */
int gt_cmd_build_import(const char *argv[GT_CMD_MAX_ARGS], const char *filepath);

/**
 * @brief Build argument vector to export a key.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] target Fingerprint, key ID, or user ID to export.
 * @param[in] is_secret True to export secret key material, false for public.
 * @param[in] armor True to export in ASCII-armored format.
 * @param[in] outfile Optional destination file path (NULL to stream to stdout).
 * @return Number of arguments populated.
 */
int gt_cmd_build_export(const char *argv[GT_CMD_MAX_ARGS],
                        const char *target, bool is_secret,
                        bool armor, const char *outfile);

/**
 * @brief Build argument vector and payload to set owner trust.
 *
 * Uses the canonical GPG --import-ownertrust interface.
 *
 * @param[out] argv Argument vector buffer.
 * @param[out] stdin_buf Buffer receiving ownertrust record string.
 * @param[in] stdin_cap Capacity of stdin_buf.
 * @param[in] fingerprint Primary fingerprint of target key.
 * @param[in] trust Assigned trust level.
 * @return Number of arguments populated.
 */
int gt_cmd_build_trust(const char *argv[GT_CMD_MAX_ARGS],
                       char *stdin_buf, size_t stdin_cap,
                       const char *fingerprint, gt_trust_level_t trust);

/**
 * @brief Build argument vector to sign a target key with a local secret key.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] signer_fpr Fingerprint of local secret key performing signature.
 * @param[in] target_fpr Fingerprint of key receiving signature.
 * @param[in] local_only True for local non-exportable signature (--quick-lsign-key).
 * @return Number of arguments populated.
 */
int gt_cmd_build_sign_key(const char *argv[GT_CMD_MAX_ARGS],
                          const char *signer_fpr, const char *target_fpr,
                          bool local_only);

/**
 * @brief Build argument vector to delete a key from the keyring.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Key fingerprint to delete.
 * @param[in] is_secret True to delete secret key, false for public key.
 * @return Number of arguments populated.
 */
int gt_cmd_build_delete_key(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, bool is_secret);

/**
 * @brief Build argument vector and response payload to generate a revocation certificate.
 *
 * @param[out] argv Argument vector buffer.
 * @param[out] stdin_buf Buffer receiving automated response choices for reason prompt.
 * @param[in] stdin_cap Capacity of stdin_buf.
 * @param[in] fingerprint Target key fingerprint.
 * @param[in] outfile Output file path for revocation certificate.
 * @param[in] reason_code Reason code: 0=No reason, 1=Compromised, 2=Superseded, 3=No longer used.
 * @param[in] description Textual description of revocation reason.
 * @return Number of arguments populated.
 */
int gt_cmd_build_revoke(const char *argv[GT_CMD_MAX_ARGS],
                        char *stdin_buf, size_t stdin_cap,
                        const char *fingerprint, const char *outfile,
                        int reason_code, const char *description);

/**
 * @brief Build argument vector to query and list keys in machine-parseable colon format.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] secret_keys True to list secret keys, false for public keys.
 * @param[in] query Optional search filter (NULL to list all).
 * @return Number of arguments populated.
 */
int gt_cmd_build_list_keys(const char *argv[GT_CMD_MAX_ARGS],
                           bool secret_keys, const char *query);

#endif /* GT_GPG_CMD_H */
