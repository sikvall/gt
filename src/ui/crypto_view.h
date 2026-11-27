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
 * @brief Interactive Encrypt Message flow (Crypto -> Encrypt Message / Ctrl+E).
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

#endif /* GT_UI_CRYPTO_VIEW_H */
