/**
 * @file key_view.h
 * @brief Keyring browser table view and modal dialogs for key management operations.
 *
 * Provides the interactive key table interface displaying key types, IDs,
 * user IDs, expiration dates, and trust states, with modal dialogs for
 * key generation, import, export, trust setting, signing, deletion,
 * revocation certificates, and educational command previews.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_KEY_VIEW_H
#define GT_UI_KEY_VIEW_H

#include "ui/layout.h"
#include <stdbool.h>

/**
 * @brief Initialize or reload the active key manager state.
 *
 * Queries GPG for public and secret keys and refreshes the internal table cache.
 */
void gt_key_view_refresh(void);

/**
 * @brief Check whether the key view is currently open and focused.
 *
 * @return true if key view is displayed, false if in background.
 */
bool gt_key_view_is_open(void);

/**
 * @brief Open and focus the key management table view.
 *
 * @param[in] secret_only True to display secret keys only, false for public keys.
 */
void gt_key_view_open(bool secret_only);

/**
 * @brief Close and hide the key management table view.
 */
void gt_key_view_close(void);

/**
 * @brief Handle keyboard input while the key view is focused.
 *
 * @param[in] ch Keystroke code.
 * @return true if key was handled, false if unhandled.
 */
bool gt_key_view_handle_key(int ch);

/**
 * @brief Render the key management table, details header, and footer hints.
 *
 * @param[in] layout Pointer to active layout geometry.
 */
void gt_key_view_render(const ui_layout_t *layout);

/**
 * @brief Show the interactive key creation dialog.
 */
void gt_key_view_action_create(void);

/**
 * @brief Trigger the file dialog to import an existing key.
 */
void gt_key_view_action_import(void);

/**
 * @brief Export the currently selected key to a file.
 */
void gt_key_view_action_export(void);

/**
 * @brief Show dialog to set owner trust for the selected key.
 */
void gt_key_view_action_trust(void);

/**
 * @brief Show dialog to sign the selected key with another secret key.
 */
void gt_key_view_action_sign(void);

/**
 * @brief Show confirmation dialog to delete the selected key.
 */
void gt_key_view_action_delete(void);

/**
 * @brief Generate a revocation certificate for the selected key.
 */
void gt_key_view_action_revoke(void);

/**
 * @brief Show educational modal with the exact GPG CLI command line.
 */
void gt_key_view_action_preview_cmd(void);

#endif /* GT_UI_KEY_VIEW_H */
