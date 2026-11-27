/**
 * @file layout.h
 * @brief Dynamic terminal geometry management and scalable layout handling.
 *
 * Tracks terminal width and height, computes viewport regions for the menu,
 * status line, and client workspace, and enforces the 80x24 baseline
 * resolution rule for feature enablement.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_LAYOUT_H
#define GT_UI_LAYOUT_H

#include <stdbool.h>

/**
 * @def UI_BASELINE_COLS
 * @brief Minimum column width required for full desktop features.
 */
#define UI_BASELINE_COLS    80

/**
 * @def UI_BASELINE_LINES
 * @brief Minimum line height required for full desktop features.
 */
#define UI_BASELINE_LINES   24

/**
 * @brief Geometry descriptor tracking dimensions and active viewport bounds.
 */
typedef struct {
    int cols;               /**< Current terminal column count */
    int lines;              /**< Current terminal line count */
    bool is_full_featured;  /**< True if dimensions meet or exceed 80x24 baseline */
    int menu_top;           /**< Row index of top menu bar (always 0) */
    int menu_height;        /**< Height of top menu bar (1 row) */
    int status_top;         /**< Row index of status line (lines - 1) */
    int status_height;      /**< Height of status bar (1 row) */
    int client_top;         /**< Start row of usable client area (row 1) */
    int client_bottom;      /**< End row of usable client area (lines - 2) */
    int client_height;      /**< Height in rows of usable client area */
    int client_width;       /**< Width in columns of usable client area */
} ui_layout_t;

/**
 * @brief Query current terminal dimensions and update layout structure.
 *
 * Recalculates viewport coordinates and evaluates whether the screen resolution
 * satisfies the 80x24 full-feature baseline.
 *
 * @param[out] layout Pointer to the layout structure to update.
 */
void ui_layout_update(ui_layout_t *layout);

/**
 * @brief Render the Borland-style desktop background across the client area.
 *
 * Clears and fills the main workspace area with the classic blue desktop pattern
 * between the menu bar and the status bar.
 *
 * @param[in] layout Pointer to active layout dimensions.
 */
void ui_desktop_render(const ui_layout_t *layout);

#endif /* GT_UI_LAYOUT_H */
