/**
 * @file gpg_cmd.h
 * @brief Canonical GPG command line builder for execution and educational preview.
 *
 * Formats canonical GPG argument lists for key generation, import, single and
 * batch export, single and batch trust modification, key signing, single and
 * batch deletion, key information updates (UIDs, expiration, subkeys),
 * revocation certificates, and listings.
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
 *
 * Sized to comfortably handle batch multi-key export and deletion commands.
 */
#define GT_CMD_MAX_ARGS 128

/**
 * @brief Configure the GPG executable path used by all command builders.
 *
 * Passing NULL or "" resets to the default ("gpg" or $GT_GPG_BIN).
 *
 * @param[in] path Path or binary name for GnuPG (e.g. "/usr/bin/gpg").
 */
void gt_gpg_set_binary(const char *path);

/**
 * @brief Retrieve the currently configured GPG executable path.
 *
 * @return Non-empty null-terminated binary path string.
 */
const char *gt_gpg_get_binary(void);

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
 * @brief Build argument vector to export a single key.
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
 * @brief Build argument vector to export multiple selected keys into one bundle.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] targets Array of fingerprints or key IDs to export.
 * @param[in] target_count Number of entries in targets.
 * @param[in] is_secret True to export secret keys, false for public keys.
 * @param[in] armor True for ASCII-armored output.
 * @param[in] outfile Optional destination file path.
 * @return Number of arguments populated.
 */
int gt_cmd_build_export_keys(const char *argv[GT_CMD_MAX_ARGS],
                             const char *const targets[], int target_count,
                             bool is_secret, bool armor, const char *outfile);

/**
 * @brief Build argument vector to export secret key(s) for backup with passphrase.
 *
 * @param[out] argv         Argument vector buffer.
 * @param[in]  targets      Array of secret key fingerprints or key IDs.
 * @param[in]  target_count Number of entries in targets.
 * @param[in]  armor        True for ASCII-armored (.asc), false for binary (.gpg).
 * @param[in]  passphrase   Optional secret key passphrase (NULL or "" if unprotected).
 * @param[in]  outfile      Destination backup file path.
 * @return Number of arguments populated.
 */
int gt_cmd_build_export_secret_keys(const char *argv[GT_CMD_MAX_ARGS],
                                    const char *const targets[], int target_count,
                                    bool armor, const char *passphrase,
                                    const char *outfile);

/**
 * @brief Build argument vector and payload to set owner trust on one key.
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
 * @brief Build argument vector and payload to set owner trust on multiple selected keys.
 *
 * @param[out] argv Argument vector buffer.
 * @param[out] stdin_buf Buffer receiving newline-separated ownertrust lines.
 * @param[in] stdin_cap Capacity of stdin_buf.
 * @param[in] fingerprints Array of primary fingerprints.
 * @param[in] count Number of fingerprints.
 * @param[in] trust Assigned trust level.
 * @return Number of arguments populated.
 */
int gt_cmd_build_trust_batch(const char *argv[GT_CMD_MAX_ARGS],
                             char *stdin_buf, size_t stdin_cap,
                             const char *const fingerprints[], int count,
                             gt_trust_level_t trust);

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
 * @brief Build argument vector to delete a single key from the keyring.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Key fingerprint to delete.
 * @param[in] is_secret True to delete secret key, false for public key.
 * @return Number of arguments populated.
 */
int gt_cmd_build_delete_key(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, bool is_secret);

/**
 * @brief Build argument vector to delete one or more selected keys in batch.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprints Array of key fingerprints to delete.
 * @param[in] count Number of fingerprints.
 * @param[in] is_secret True to delete secret keys, false for public keys.
 * @return Number of arguments populated.
 */
int gt_cmd_build_delete_keys(const char *argv[GT_CMD_MAX_ARGS],
                             const char *const fingerprints[], int count,
                             bool is_secret);

/**
 * @brief Build argument vector to add a new User ID to an existing secret key.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Primary fingerprint of key to update.
 * @param[in] uid_str Formatted User ID string (e.g. "Name (Comment) <email>").
 * @param[in] passphrase Optional key passphrase (NULL or "" if unprotected).
 * @return Number of arguments populated.
 */
int gt_cmd_build_add_uid(const char *argv[GT_CMD_MAX_ARGS],
                         const char *fingerprint, const char *uid_str,
                         const char *passphrase);

/**
 * @brief Build argument vector to promote a User ID to primary on a key.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Primary fingerprint of key to update.
 * @param[in] uid_str Exact User ID string to mark primary.
 * @param[in] passphrase Optional key passphrase (NULL or "" if unprotected).
 * @return Number of arguments populated.
 */
int gt_cmd_build_set_primary_uid(const char *argv[GT_CMD_MAX_ARGS],
                                 const char *fingerprint, const char *uid_str,
                                 const char *passphrase);

/**
 * @brief Build argument vector to revoke a secondary User ID on a key.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Primary fingerprint of key to update.
 * @param[in] uid_str Exact User ID string to revoke.
 * @param[in] passphrase Optional key passphrase (NULL or "" if unprotected).
 * @return Number of arguments populated.
 */
int gt_cmd_build_revoke_uid(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, const char *uid_str,
                            const char *passphrase);

/**
 * @brief Build argument vector to change key or subkey expiration date.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Primary fingerprint of key to update.
 * @param[in] expire_date Expiration spec ("0", "30d", "1y", "2y", "YYYY-MM-DD").
 * @param[in] subkey_glob Optional subkey selector ("*" for all subkeys, or NULL for primary).
 * @param[in] passphrase Optional key passphrase (NULL or "" if unprotected).
 * @return Number of arguments populated.
 */
int gt_cmd_build_set_expire(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, const char *expire_date,
                            const char *subkey_glob, const char *passphrase);

/**
 * @brief Build argument vector to append a new subkey to an existing key.
 *
 * @param[out] argv Argument vector buffer.
 * @param[in] fingerprint Primary fingerprint of key to update.
 * @param[in] algo Algorithm spec (e.g. "rsa3072", "rsa4096", "ed25519", "cv25519").
 * @param[in] usage Subkey usage ("encr", "sign", "auth", or "default").
 * @param[in] expire_date Expiration spec ("0", "1y", "2y", etc.).
 * @param[in] passphrase Optional key passphrase (NULL or "" if unprotected).
 * @return Number of arguments populated.
 */
int gt_cmd_build_add_subkey(const char *argv[GT_CMD_MAX_ARGS],
                            const char *fingerprint, const char *algo,
                            const char *usage, const char *expire_date,
                            const char *passphrase);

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

/**
 * @brief Build argument vector to encrypt stdin message data (armored).
 *
 * When @p recipient_count > 0, encrypts to all specified recipient fingerprints
 * (using --encrypt -r ...). When @p recipient_count == 0, performs symmetric
 * passphrase encryption (--symmetric). Optionally signs simultaneously when
 * @p signer_fpr is non-empty.
 *
 * @param[out] argv            Argument vector buffer.
 * @param[in]  recipients      Array of recipient key IDs or fingerprints (may be NULL if symmetric).
 * @param[in]  recipient_count Number of recipients (0 for symmetric encryption).
 * @param[in]  armor           True for ASCII-armored output.
 * @param[in]  signer_fpr      Optional secret key fingerprint to also sign (NULL to skip).
 * @param[in]  passphrase      Optional passphrase for symmetric or signing key.
 * @param[in]  infile          Optional input file path (NULL to read from stdin).
 * @param[in]  outfile         Optional destination file path (NULL to emit to stdout).
 * @return Number of arguments populated.
 */
int gt_cmd_build_encrypt(const char *argv[GT_CMD_MAX_ARGS],
                         const char *const recipients[], int recipient_count,
                         bool armor, const char *signer_fpr,
                         const char *passphrase, const char *infile,
                         const char *outfile);

/**
 * @brief Build argument vector to sign a file on disk (clearsign, detached armor, or binary .sig).
 *
 * @param[out] argv            Output argument array.
 * @param[in]  signer_fpr      Optional local secret key fingerprint (--local-user).
 * @param[in]  clearsign       True for --clearsign, false for detached signature.
 * @param[in]  armor           True for ASCII-armored detached signature (.asc), false for binary (.sig).
 * @param[in]  passphrase      Optional secret key passphrase.
 * @param[in]  infile          Input file path to sign.
 * @param[in]  outfile         Destination output signature/signed file path.
 * @return Number of arguments populated into argv, or 0 on error.
 */
int gt_cmd_build_sign_file(const char *argv[GT_CMD_MAX_ARGS],
                           const char *signer_fpr, bool clearsign, bool armor,
                           const char *passphrase, const char *infile,
                           const char *outfile);

/**
 * @brief Build argument vector to decrypt PGP data from stdin or a file.
 *
 * @param[out] argv       Argument vector buffer.
 * @param[in]  passphrase Optional passphrase (NULL or "" if unprotected/agent).
 * @param[in]  infile     Optional input file path (NULL to read from stdin).
 * @param[in]  outfile    Optional output file path (NULL to write to stdout).
 * @return Number of arguments populated.
 */
int gt_cmd_build_decrypt(const char *argv[GT_CMD_MAX_ARGS],
                         const char *passphrase,
                         const char *infile, const char *outfile);

/**
 * @brief Build argument vector to sign a message from stdin (clearsign or detached).
 *
 * @param[out] argv       Argument vector buffer.
 * @param[in]  signer_fpr Optional signing secret key fingerprint (NULL for default key).
 * @param[in]  clearsign  True for --clearsign, false for armored --detach-sign.
 * @param[in]  passphrase Optional secret key passphrase.
 * @param[in]  outfile    Optional output file path (NULL to write to stdout).
 * @return Number of arguments populated.
 */
int gt_cmd_build_sign_msg(const char *argv[GT_CMD_MAX_ARGS],
                          const char *signer_fpr, bool clearsign,
                          const char *passphrase, const char *outfile);

/**
 * @brief Build argument vector to verify a signed message (inline stdin or detached files).
 *
 * @param[out] argv      Argument vector buffer.
 * @param[in]  sig_file  Optional detached signature or signed file path (NULL for stdin).
 * @param[in]  data_file Optional signed data file when sig_file is detached (may be NULL).
 * @return Number of arguments populated.
 */
int gt_cmd_build_verify_msg(const char *argv[GT_CMD_MAX_ARGS],
                            const char *sig_file, const char *data_file);

#endif /* GT_GPG_CMD_H */
