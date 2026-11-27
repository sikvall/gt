/**
 * @file colors.h
 * @brief Borland-inspired color scheme definitions and initialization for gt.
 *
 * Provides color pairs resembling the classic Turbo Vision / Borland C++
 * IDE: rich blue background, cyan/gray menu and status bars, high-contrast
 * hotkey highlights, terminal command bar, and inverted active selection bars.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_COLORS_H
#define GT_UI_COLORS_H

#include <curses.h>
#include <stdbool.h>

/**
 * @brief Color pair identifiers used throughout the application.
 */
typedef enum {
    UI_COLOR_PAIR_DEFAULT = 0,     /**< Terminal default pair */
    UI_COLOR_PAIR_DESKTOP = 1,     /**< Blue desktop background */
    UI_COLOR_PAIR_MENUBAR = 2,     /**< Top menu bar & dropdown background */
    UI_COLOR_PAIR_MENU_HOTKEY = 3, /**< Red/yellow hotkey letter on menu */
    UI_COLOR_PAIR_MENU_SEL = 4,    /**< Selected menu item (inverted) */
    UI_COLOR_PAIR_MENU_SEL_HK = 5, /**< Hotkey on selected menu item */
    UI_COLOR_PAIR_STATUS = 6,      /**< Bottom status line text */
    UI_COLOR_PAIR_STATUS_KEY = 7,  /**< Highlighted key indicators in status */
    UI_COLOR_PAIR_STATUS_WARN = 8, /**< Warning indicator in status bar */
    UI_COLOR_PAIR_WINDOW = 9,      /**< Standard dialog/window background */
    UI_COLOR_PAIR_BORDER = 10,     /**< Window borders and framing */
    UI_COLOR_PAIR_APP_TITLE = 11,  /**< Application name & version in menu bar */
    UI_COLOR_PAIR_CMDBAR = 12,     /**< Educational GPG command line bar text */
    UI_COLOR_PAIR_CMDBAR_LBL = 13  /**< Prompt prefix on GPG command line bar */
} ui_color_pair_t;

/**
 * @brief Initialize all color pairs for the Borland-inspired theme.
 *
 * Checks terminal color capabilities and sets up foreground and background
 * definitions for menus, status bar, command line bar, desktop, and hotkeys.
 *
 * @return true if colors were successfully initialized, false if monochrome.
 */
bool ui_colors_init(void);

#endif /* GT_UI_COLORS_H */
