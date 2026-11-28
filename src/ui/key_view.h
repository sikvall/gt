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
#include "model/key.h"
#include <stdbool.h>
#include <time.h>
#include <curses.h>

/**
 * @brief Health / expiration status classification for keyring badges.
 */
typedef enum {
    GT_KEY_HEALTH_OK = 0,        /**< Valid and not expiring within 30 days */
    GT_KEY_HEALTH_EXPIRING_SOON, /**< Valid but expiring within 30 days */
    GT_KEY_HEALTH_EXPIRED,       /**< Past expiration date */
    GT_KEY_HEALTH_REVOKED        /**< Revoked key */
} gt_key_health_t;

/**
 * @brief Evaluate the health status of a key relative to @p now.
 *
 * @param[in] key Pointer to key model.
 * @param[in] now Reference Unix timestamp (pass time(NULL) in live UI).
 * @return Health classification enum.
 */
gt_key_health_t gt_key_assess_health(const gt_key_t *key, time_t now);

/**
 * @brief Return the short visual badge string ("[OK]", "[<30d]", "[EXP]", "[REV]").
 *
 * @param[in] health Health classification enum.
 * @return Static null-terminated badge string.
 */
const char *gt_key_health_badge(gt_key_health_t health);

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
 * @brief Export all selected keys (or current cursor key) in ASCII-armored or binary format.
 */
void gt_key_view_action_export(void);

/**
 * @brief Export secret key(s) for backup with security warning, format choice, and passphrase.
 */
void gt_key_view_action_export_secret(void);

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

/**
 * @brief Compute GPG expiration spec and YYYY-MM-DD preview for a preset index.
 *
 * Presets: 0=30d, 1=90d, 2=182d (6m), 3=1y, 4=2y, 5=5y, 6=Never ("0").
 *
 * @param[in]  preset_idx Preset selector index (0..6).
 * @param[out] out_spec   Buffer receiving GPG expiration spec ("1y", "0", etc.).
 * @param[in]  spec_cap   Capacity of out_spec.
 * @param[out] out_date   Buffer receiving formatted "YYYY-MM-DD" or "Never".
 * @param[in]  date_cap   Capacity of out_date.
 */
void gt_key_compute_expire_preview(int preset_idx,
                                   char *out_spec, size_t spec_cap,
                                   char *out_date, size_t date_cap);

/**
 * @brief Validate a custom future calendar expiration date formatted as YYYY-MM-DD.
 *
 * Checks exact YYYY-MM-DD syntax, month/day/leap-year validity, and verifies
 * that the date lies strictly after today's local date.
 *
 * @param[in] yyyy_mm_dd Null-terminated candidate date string.
 * @return true if valid future calendar date, false otherwise.
 */
bool gt_key_validate_custom_date(const char *yyyy_mm_dd);

#endif /* GT_UI_KEY_VIEW_H */
