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
 * @brief 4c. Export one or more secret keys for backup (ASCII-armored or binary).
 *
 * @param[in]  targets      Array of secret key fingerprints or key IDs.
 * @param[in]  target_count Number of entries in targets.
 * @param[in]  armor        True for ASCII-armored (.asc), false for binary (.gpg).
 * @param[in]  passphrase   Optional secret key passphrase (NULL or "" if unprotected).
 * @param[in]  outfile      Destination backup file path.
 * @param[out] cmd_out      Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap      Capacity of cmd_out.
 * @param[out] err_out      Optional buffer receiving error details.
 * @param[in]  err_cap      Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_export_secret_keys(const char *const targets[], int target_count,
                               bool armor, const char *passphrase,
                               const char *outfile,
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

/**
 * @brief 9. Encrypt a plaintext buffer (recipient public-key or symmetric).
 *
 * @param[in]  plaintext       Input plaintext buffer.
 * @param[in]  plain_len       Length of plaintext in bytes.
 * @param[in]  recipients      Array of recipient fingerprints (NULL if symmetric).
 * @param[in]  recipient_count Number of recipients (0 for symmetric encryption).
 * @param[in]  signer_fpr      Optional secret key fingerprint to sign while encrypting.
 * @param[in]  passphrase      Optional passphrase (used for symmetric or signing key).
 * @param[out] out_armored     Receives dynamically allocated ASCII-armored PGP block (caller frees).
 * @param[out] cmd_out         Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap         Capacity of cmd_out.
 * @param[out] err_out         Optional buffer receiving error details.
 * @param[in]  err_cap         Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_encrypt_buffer(const char *plaintext, size_t plain_len,
                           const char *const recipients[], int recipient_count,
                           const char *signer_fpr, const char *passphrase,
                           char **out_armored,
                           char *cmd_out, size_t cmd_cap,
                           char *err_out, size_t err_cap);

/**
 * @brief 10. Decrypt an ASCII-armored or binary PGP message buffer.
 *
 * @param[in]  ciphertext   Input PGP message buffer.
 * @param[in]  cipher_len   Byte length of ciphertext buffer.
 * @param[in]  passphrase   Optional secret key or symmetric passphrase.
 * @param[out] out_plain    Receives dynamically allocated decrypted plaintext (caller frees).
 * @param[out] out_plain_len Optional pointer receiving decrypted byte length.
 * @param[out] sig_summary  Optional buffer receiving signature status if signed.
 * @param[in]  sig_cap      Capacity of sig_summary.
 * @param[out] cmd_out      Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap      Capacity of cmd_out.
 * @param[out] err_out      Optional buffer receiving error details.
 * @param[in]  err_cap      Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_decrypt_buffer(const char *ciphertext, size_t cipher_len,
                           const char *passphrase,
                           char **out_plain, size_t *out_plain_len,
                           char *sig_summary, size_t sig_cap,
                           char *cmd_out, size_t cmd_cap,
                           char *err_out, size_t err_cap);

/**
 * @brief 10b. Decrypt one or more ASCII-armored OpenPGP blocks inside a mixed buffer.
 *
 * Preserves all unencrypted text before, between, and after OpenPGP
 * `-----BEGIN PGP MESSAGE-----` ... `-----END PGP MESSAGE-----` blocks,
 * replacing only the encrypted block(s) with their decrypted plaintext.
 *
 * @param[in]  input           Buffer containing mixed unencrypted text and PGP block(s).
 * @param[in]  input_len       Byte length of input.
 * @param[in]  passphrase      Optional secret key or symmetric passphrase (may be NULL).
 * @param[out] out_text        Heap-allocated combined result (caller must free).
 * @param[out] out_len         Byte length of @p out_text.
 * @param[out] out_blocks      Optional count of decrypted PGP blocks.
 * @param[out] sig_summary     Optional buffer receiving signature status if signed.
 * @param[in]  sig_cap         Capacity of sig_summary.
 * @param[out] cmd_out         Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap         Capacity of cmd_out.
 * @param[out] err_out         Optional buffer receiving error details.
 * @param[in]  err_cap         Capacity of err_out.
 * @return true if at least one PGP block was found and all blocks decrypted cleanly.
 */
bool gt_ops_decrypt_mixed_buffer(const char *input, size_t input_len,
                                 const char *passphrase,
                                 char **out_text, size_t *out_len,
                                 int *out_blocks,
                                 char *sig_summary, size_t sig_cap,
                                 char *cmd_out, size_t cmd_cap,
                                 char *err_out, size_t err_cap);

/**
 * @brief 11. Sign a message buffer (clearsign or detached ASCII signature).
 *
 * @param[in]  plaintext   Input message buffer to sign.
 * @param[in]  plain_len   Length of input message in bytes.
 * @param[in]  signer_fpr  Optional secret key fingerprint (NULL for default secret key).
 * @param[in]  clearsign   True for --clearsign, false for armored --detach-sign.
 * @param[in]  passphrase  Optional secret key passphrase.
 * @param[out] out_signed  Receives dynamically allocated signed output (caller frees).
 * @param[out] cmd_out     Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap     Capacity of cmd_out.
 * @param[out] err_out     Optional buffer receiving error details.
 * @param[in]  err_cap     Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_sign_buffer(const char *plaintext, size_t plain_len,
                        const char *signer_fpr, bool clearsign,
                        const char *passphrase,
                        char **out_signed,
                        char *cmd_out, size_t cmd_cap,
                        char *err_out, size_t err_cap);

/**
 * @brief 12. Verify a signed message buffer or detached signature file.
 *
 * @param[in]  signed_buf  Inline/clearsigned message buffer (ignored if sig_file != NULL).
 * @param[in]  signed_len  Length of signed_buf in bytes.
 * @param[in]  sig_file    Optional path to signed file or detached .sig/.asc file.
 * @param[in]  data_file   Optional path to data file when sig_file is a detached signature.
 * @param[out] summary_out Buffer receiving human-readable signer & verification details.
 * @param[in]  summary_cap Capacity of summary_out.
 * @param[out] cmd_out     Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap     Capacity of cmd_out.
 * @return true if signature is cryptographically valid (GOODSIG), false otherwise.
 */
bool gt_ops_verify_signature(const char *signed_buf, size_t signed_len,
                             const char *sig_file, const char *data_file,
                             char *summary_out, size_t summary_cap,
                             char *cmd_out, size_t cmd_cap);

/**
 * @brief 13. Encrypt an existing file on disk to a target file.
 *
 * @param[in]  infile          Source file path to encrypt.
 * @param[in]  outfile         Destination encrypted file path.
 * @param[in]  recipients      Array of recipient key IDs or fingerprints (NULL if symmetric).
 * @param[in]  recipient_count Number of recipients (0 for symmetric encryption).
 * @param[in]  armor           True for ASCII-armored (.asc), false for binary (.gpg).
 * @param[in]  signer_fpr      Optional secret key fingerprint to also sign (NULL to skip).
 * @param[in]  passphrase      Optional passphrase (for symmetric or signing key).
 * @param[out] cmd_out         Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap         Capacity of cmd_out.
 * @param[out] err_out         Optional buffer receiving error details.
 * @param[in]  err_cap         Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_encrypt_file(const char *infile, const char *outfile,
                         const char *const recipients[], int recipient_count,
                         bool armor, const char *signer_fpr,
                         const char *passphrase,
                         char *cmd_out, size_t cmd_cap,
                         char *err_out, size_t err_cap);

/**
 * @brief 14. Decrypt an encrypted file on disk to a target file.
 *
 * @param[in]  infile          Source encrypted file path (.asc or .gpg).
 * @param[in]  outfile         Destination decrypted file path.
 * @param[in]  passphrase      Optional secret key or symmetric passphrase.
 * @param[out] sig_summary     Optional buffer receiving signature status if signed.
 * @param[in]  sig_cap         Capacity of sig_summary.
 * @param[out] cmd_out         Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap         Capacity of cmd_out.
 * @param[out] err_out         Optional buffer receiving error details.
 * @param[in]  err_cap         Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_decrypt_file(const char *infile, const char *outfile,
                         const char *passphrase,
                         char *sig_summary, size_t sig_cap,
                         char *cmd_out, size_t cmd_cap,
                         char *err_out, size_t err_cap);

/**
 * @brief 15. Sign a file on disk (detached signature or clearsign).
 *
 * @param[in]  infile          Source file path to sign.
 * @param[in]  outfile         Destination signature or signed file path.
 * @param[in]  signer_fpr      Optional secret key fingerprint (NULL for default).
 * @param[in]  clearsign       True for --clearsign, false for detached signature.
 * @param[in]  armor           True for armored ASCII (.asc), false for binary (.sig).
 * @param[in]  passphrase      Optional secret key passphrase.
 * @param[out] cmd_out         Optional buffer receiving executed CLI command.
 * @param[in]  cmd_cap         Capacity of cmd_out.
 * @param[out] err_out         Optional buffer receiving error details.
 * @param[in]  err_cap         Capacity of err_out.
 * @return true on success, false on error.
 */
bool gt_ops_sign_file(const char *infile, const char *outfile,
                      const char *signer_fpr, bool clearsign, bool armor,
                      const char *passphrase,
                      char *cmd_out, size_t cmd_cap,
                      char *err_out, size_t err_cap);

#endif /* GT_GPG_OPS_H */
