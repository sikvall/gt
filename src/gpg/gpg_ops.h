/**
 * @file gpg_ops.h
 * @brief High-level GPG key management, batch selection, and key update operations.
 *
 * Coordinates argument building, subprocess execution, error collection, and
 * educational CLI command logging for single-key and multi-selected key
 * management: creation, import, trust, export, signing, deletion, key info
 * updates (User IDs, expiration, subkeys), and revocation certificates.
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
 */
bool gt_ops_list_keys(gt_keyring_t *keyring, bool secret_keys,
                      const char *query, char *cmd_out, size_t cmd_cap);

/**
 * @brief 1. Create a new GPG keypair.
 */
bool gt_ops_create_key(const gt_key_gen_params_t *params,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 2. Import an existing key from disk.
 */
bool gt_ops_import_key(const char *filepath,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 3a. Set owner trust on a single key.
 */
bool gt_ops_set_trust(const char *fingerprint, gt_trust_level_t trust,
                      char *cmd_out, size_t cmd_cap,
                      char *err_out, size_t err_cap);

/**
 * @brief 3b. Set owner trust on multiple selected keys in batch.
 */
bool gt_ops_set_trust_batch(const char *const fingerprints[], int count,
                            gt_trust_level_t trust,
                            char *cmd_out, size_t cmd_cap,
                            char *err_out, size_t err_cap);

/**
 * @brief 4a. Export a single public or secret key to a file.
 */
bool gt_ops_export_key(const char *target, bool is_secret, bool armor,
                       const char *outfile,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 4b. Export one or more selected keys into a single keyring/armored file.
 */
bool gt_ops_export_keys(const char *const targets[], int target_count,
                        bool is_secret, bool armor, const char *outfile,
                        char *cmd_out, size_t cmd_cap,
                        char *err_out, size_t err_cap);

/**
 * @brief 5. Sign a key with another key on the keyring.
 */
bool gt_ops_sign_key(const char *signer_fpr, const char *target_fpr,
                     bool local_only,
                     char *cmd_out, size_t cmd_cap,
                     char *err_out, size_t err_cap);

/**
 * @brief 6a. Delete a single key from the keyring.
 */
bool gt_ops_delete_key(const char *fingerprint, bool is_secret,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 6b. Delete one or more selected keys from the keyring.
 *
 * @param[in] fingerprints Array of fingerprints to delete.
 * @param[in] count Number of fingerprints.
 * @param[in] is_secret True to delete secret keys only.
 * @param[in] delete_both If true, deletes any matching secret keys first and
 *                        then deletes the public keys so owned keys remove cleanly.
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_delete_keys(const char *const fingerprints[], int count,
                        bool is_secret, bool delete_both,
                        char *cmd_out, size_t cmd_cap,
                        char *err_out, size_t err_cap);

/**
 * @brief 7. Generate a revocation certificate for a key.
 */
bool gt_ops_revoke_key(const char *fingerprint, const char *outfile,
                       int reason_code, const char *description,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 8a. Update key info: add a new User ID (and optionally make it primary).
 *
 * @param[in] fingerprint Primary fingerprint of target secret key.
 * @param[in] name Real name for the new User ID.
 * @param[in] email Optional email address.
 * @param[in] comment Optional comment.
 * @param[in] set_primary True to promote the new UID to primary UID.
 * @param[in] passphrase Optional passphrase (NULL or "" if unprotected).
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_add_uid(const char *fingerprint, const char *name,
                    const char *email, const char *comment,
                    bool set_primary, const char *passphrase,
                    char *cmd_out, size_t cmd_cap,
                    char *err_out, size_t err_cap);

/**
 * @brief 8b. Update key info: revoke an existing secondary User ID.
 */
bool gt_ops_revoke_uid(const char *fingerprint, const char *uid_str,
                       const char *passphrase,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 8c. Update key info: change primary key (and optionally subkey) expiration.
 *
 * @param[in] fingerprint Primary fingerprint of target secret key.
 * @param[in] expire_date Expiration spec ("0", "30d", "1y", "2y", "YYYY-MM-DD").
 * @param[in] include_subkeys True to also update expiration on all subkeys ('*').
 * @param[in] passphrase Optional passphrase (NULL or "" if unprotected).
 * @param[out] cmd_out Buffer receiving equivalent CLI command string.
 * @param[in] cmd_cap Capacity of cmd_out.
 * @param[out] err_out Buffer receiving error message.
 * @param[in] err_cap Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_set_expire(const char *fingerprint, const char *expire_date,
                       bool include_subkeys, const char *passphrase,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

/**
 * @brief 8d. Update key info: add a new subkey to an existing secret key.
 */
bool gt_ops_add_subkey(const char *fingerprint, const char *algo,
                       const char *usage, const char *expire_date,
                       const char *passphrase,
                       char *cmd_out, size_t cmd_cap,
                       char *err_out, size_t err_cap);

#endif /* GT_GPG_OPS_H */
