/**
 * @file gpg_ops.h
 * @brief High-level key operations engine implementing the 7 core management functions.
 *
 * Coordinates argument building, subprocess execution, error collection, and
 * educational CLI command logging for:
 * 1. Key creation
 * 2. Key import
 * 3. Trust assignment
 * 4. Key export
 * 5. Key signing
 * 6. Key deletion
 * 7. Revocation certificate generation
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_GPG_OPS_H
#define GT_GPG_OPS_H

#include "model/key.h"
#include "gpg/gpg_cmd.h"
#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Populate a keyring container with public or secret keys.
 *
 * @param[out] keyring Container receiving parsed keys.
 * @param[in] secret_keys True to list secret keys, false for public.
 * @param[in] query Optional search term (NULL to fetch all).
 * @param[out] cmd_out Optional buffer receiving the executed command line.
 * @param[in] cmd_cap Capacity of cmd_out buffer.
 * @return true on success, false on error.
 */
bool gt_ops_list_keys(gt_keyring_t *keyring, bool secret_keys,
                      const char *query, char *cmd_out, size_t cmd_cap);

/**
 * @brief 1. Create a new GPG keypair.
 *
 * @param[in] params Key creation parameters (name, email, algo, length, expiry).
 * @param[out] cmd_out Buffer receiving the equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error messages on failure.
 * @param[in] err_cap Capacity of err_out.
 * @return true on successful generation, false on error.
 */
bool gt_ops_create_key(const gt_key_gen_params_t *params,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 2. Import an existing key from disk.
 *
 * @param[in] filepath Path to public or secret key file.
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true if key was imported, false otherwise.
 */
bool gt_ops_import_key(const char *filepath,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 3. Set owner trust of a key.
 *
 * @param[in] fingerprint Primary fingerprint of target key.
 * @param[in] trust Assigned trust level (Undefined, Never, Marginal, Full, Ultimate).
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_set_trust(const char *fingerprint, gt_trust_level_t trust,
                      char *cmd_out, size_t cmd_cap,
                      char *err_out, size_t err_cap);

/**
 * @brief 4. Export public or secret keys to a file or buffer.
 *
 * @param[in] target Fingerprint, Key ID, or User ID to export.
 * @param[in] is_secret True to export secret key, false for public.
 * @param[in] armor True for ASCII-armored text format (.asc).
 * @param[in] outfile Destination file path (or NULL to output to stdout_buf).
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_export_key(const char *target, bool is_secret, bool armor,
                       const char *outfile,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 5. Sign a key with another key on the keyring.
 *
 * @param[in] signer_fpr Fingerprint of local secret key performing signature.
 * @param[in] target_fpr Fingerprint of target key to sign.
 * @param[in] local_only True for local-only signature (--quick-lsign-key).
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_sign_key(const char *signer_fpr, const char *target_fpr,
                     bool local_only,
                     char *cmd_out, size_t cmd_cap,
                     char *err_out, size_t err_cap);

/**
 * @brief 6. Delete a key from the keyring.
 *
 * @param[in] fingerprint Fingerprint of key to delete.
 * @param[in] is_secret True to delete secret key, false for public key.
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_delete_key(const char *fingerprint, bool is_secret,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 7. Generate a revocation certificate for a key.
 *
 * @param[in] fingerprint Fingerprint of target key.
 * @param[in] outfile Path where revocation certificate file will be written.
 * @param[in] reason_code Revocation reason code (0=No reason, 1=Compromised, 2=Superseded, 3=No longer used).
 * @param[in] description Textual reason description.
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_revoke_key(const char *fingerprint, const char *outfile,
                       int reason_code, const char *description,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

#endif /* GT_GPG_OPS_H */
