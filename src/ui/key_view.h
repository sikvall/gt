/**
 * @file key_view.h
 * @brief Keyring browser table view with multi-selection and key update modals.
 *
 * Provides the interactive key table interface supporting Up/Down/PgUp/PgDn
 * navigation, Insert/Space multi-key tagging, and single or batch operations
 * for key creation, import, export, trust assignment, key info updates
 * (UIDs, expiration, subkeys), signing, deletion, revocation certificates,
 * and educational command previews.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_KEY_VIEW_H
#define GT_UI_KEY_VIEW_H

#include "ui/layout.h"
#include <stdbool.h>
#include <curses.h>

/**
 * @brief Reload the active key manager state while preserving marked keys.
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
 * Supports Up/Down/PgUp/PgDn/Home/End cursor navigation, Insert and Space
 * key selection toggling, +, -, and * batch selection helpers, and action hotkeys.
 *
 * @param[in] ch Keystroke code.
 * @return true if key was handled, false if unhandled.
 */
bool gt_key_view_handle_key(int ch);

/**
 * @brief Render the key management table, selection markers, details pane, and actions.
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
 * @brief Export all selected keys (or current cursor key) to an armored file.
 */
void gt_key_view_action_export(void);

/**
 * @brief Open the Update Key Information dialog for selected/current key(s).
 *
 * Allows adding/updating User IDs, revoking secondary UIDs, changing key and
 * subkey expiration dates, updating owner trust, and adding new subkeys.
 */
void gt_key_view_action_update(void);

/**
 * @brief Show dialog to set owner trust for selected/current key(s).
 */
void gt_key_view_action_trust(void);

/**
 * @brief Show dialog to sign the selected key with a local secret key.
 */
void gt_key_view_action_sign(void);

/**
 * @brief Show confirmation dialog to delete selected/current key(s).
 */
void gt_key_view_action_delete(void);

/**
 * @brief Generate a revocation certificate for the current key.
 */
void gt_key_view_action_revoke(void);

/**
 * @brief Show educational modal with the exact GPG CLI command line.
 */
void gt_key_view_action_preview_cmd(void);

/**
 * @brief Handle mouse click events inside the Key Manager table and action bar.
 *
 * @param[in] layout  Pointer to active layout geometry.
 * @param[in] mouse_x 0-based column of mouse event.
 * @param[in] mouse_y 0-based row of mouse event.
 * @param[in] bstate  ncurses MEVENT button state bitmask.
 * @return true if the click was handled by Key Manager, false otherwise.
 */
bool gt_key_view_handle_mouse(const ui_layout_t *layout,
                              int mouse_x, int mouse_y, mmask_t bstate);

#endif /* GT_UI_KEY_VIEW_H */
