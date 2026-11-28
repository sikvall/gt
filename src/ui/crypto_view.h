/**
 * @file crypto_view.h
 * @brief Interactive UEI-styled modals for Encrypt, Decrypt, Sign, and Verify.
 *
 * Connects the Crypto menu and Markdown editor to GnuPG message operations,
 * providing multi-recipient public-key and symmetric encryption, armored and
 * binary file/buffer decryption, clearsign and detached signing, and inline
 * or detached signature verification with live educational CLI feedback.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_CRYPTO_VIEW_H
#define GT_UI_CRYPTO_VIEW_H

/**
 * @brief Interactive Encrypt Message flow (Message -> Encrypt Message / Ctrl+R).
 *
 * Encrypts the active Markdown editor buffer (or prompts to open a file if
 * empty) using either selected public-key recipients (-r) or symmetric
 * passphrase encryption (--symmetric), with optional simultaneous signing.
 * Places the resulting ASCII-armored PGP block into the editor.
 */
void gt_crypto_action_encrypt(void);

/**
 * @brief Interactive Decrypt Message flow (Crypto -> Decrypt Message / Ctrl+D).
 *
 * Decrypts an OpenPGP block in the active editor buffer, or prompts via the
 * File Dialog to load an encrypted .asc / .gpg file, and displays the
 * decrypted Markdown/text in the full-screen editor.
 */
void gt_crypto_action_decrypt(void);

/**
 * @brief Interactive Sign Message flow (Crypto -> Sign Message / Ctrl+B).
 *
 * Signs the active editor buffer (or a loaded file) with a chosen local
 * secret key in either Clearsign (--clearsign) or Detached Armored Signature
 * (--armor --detach-sign) format, placing the output into the editor.
 */
void gt_crypto_action_sign(void);

/**
 * @brief Interactive Verify Signature flow (Crypto -> Verify Sign / Ctrl+Y).
 *
 * Verifies an inline/clearsigned OpenPGP message in the editor, a signed file
 * on disk, or a detached signature (.sig/.asc) paired with its target file,
 * and presents a detailed cryptographic verification modal.
 */
void gt_crypto_action_verify(void);

/**
 * @brief Interactive Encrypt File flow (File -> Encrypt File...).
 *
 * Prompts user to select an input file on disk, choose public-key recipients
 * or symmetric passphrase mode, ASCII-armored (.asc) or binary (.gpg) output,
 * with explicit choice to sign before encrypting, and saves to an output file.
 */
void gt_crypto_action_encrypt_file(void);

/**
 * @brief Interactive Decrypt File flow (File -> Decrypt File...).
 *
 * Prompts user to select an encrypted file on disk (.asc / .gpg), enter the
 * passphrase if needed, and saves the decrypted file to a target destination,
 * showing embedded signature verification details if present.
 */
void gt_crypto_action_decrypt_file(void);

/**
 * @brief Interactive Sign File flow (File -> Sign File...).
 *
 * Prompts user to select a file on disk, select a signing secret key, choose
 * between detached armored (.asc), detached binary (.sig), or clearsigned (.asc)
 * formats, and writes the resulting signature file.
 */
void gt_crypto_action_sign_file(void);

/**
 * @brief Interactive Verify Signature on File flow (File -> Verify File Signature...).
 *
 * Prompts user to verify either a detached signature (.sig / .asc) against its
 * target data file or a clearsigned/inline signed file, displaying full signer
 * identity and cryptographic validation results.
 */
void gt_crypto_action_verify_file(void);

#endif /* GT_UI_CRYPTO_VIEW_H */
