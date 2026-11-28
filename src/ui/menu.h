/**
 * @file menu.h
 * @brief Top menu bar, dropdown navigation, and mouse click system.
 *
 * Implements the application menu bar with title & version display, unique
 * first-letter access keys, F9/Ctrl+T activation, Alt+letter direct shortcuts,
 * keyboard navigation, and mouse click hit-testing on top-bar menus and
 * dropdown menu choices.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_MENU_H
#define GT_UI_MENU_H

#include "ui/layout.h"
#include <stdbool.h>
#include <curses.h>

/**
 * @def UI_MENU_MAX_ITEMS
 * @brief Maximum items per individual dropdown menu.
 */
#define UI_MENU_MAX_ITEMS 16

/**
 * @def UI_MENU_MAX_MENUS
 * @brief Maximum number of top-level menus in the menu bar.
 */
#define UI_MENU_MAX_MENUS 8

/**
 * @brief Identifiers for menu actions triggered by user selection.
 */
typedef enum {
    MENU_ACTION_NONE = 0,

    /* File Menu Actions */
    MENU_ACTION_FILE_NEW,
    MENU_ACTION_FILE_OPEN,
    MENU_ACTION_FILE_SAVE,
    MENU_ACTION_FILE_ENCRYPT,
    MENU_ACTION_FILE_DECRYPT,
    MENU_ACTION_FILE_SIGN,
    MENU_ACTION_FILE_VERIFY,
    MENU_ACTION_FILE_COMMAND_LOG,
    MENU_ACTION_FILE_EXIT,

    /* Message Menu Actions */
    MENU_ACTION_MSG_ENCRYPT,
    MENU_ACTION_MSG_DECRYPT,
    MENU_ACTION_MSG_SIGN,
    MENU_ACTION_MSG_VERIFY,

#define MENU_ACTION_CRYPTO_ENCRYPT MENU_ACTION_MSG_ENCRYPT
#define MENU_ACTION_CRYPTO_DECRYPT MENU_ACTION_MSG_DECRYPT
#define MENU_ACTION_CRYPTO_SIGN    MENU_ACTION_MSG_SIGN
#define MENU_ACTION_CRYPTO_VERIFY  MENU_ACTION_MSG_VERIFY

    /* Keys Menu Actions */
    MENU_ACTION_KEYS_LIST_PUB,
    MENU_ACTION_KEYS_LIST_SEC,
    MENU_ACTION_KEYS_SEARCH,
    MENU_ACTION_KEYS_IMPORT,
    MENU_ACTION_KEYS_EXPORT,
    MENU_ACTION_KEYS_EXPORT_SEC,
    MENU_ACTION_KEYS_REVOKE,
    MENU_ACTION_KEYS_UPDATE,
    MENU_ACTION_KEYS_DELETE,
    MENU_ACTION_KEYS_GENERATE,

    /* Settings Menu Actions */
    MENU_ACTION_SETTINGS_GPG_PATH,
    MENU_ACTION_SETTINGS_KEYSERVER,
    MENU_ACTION_SETTINGS_DISPLAY,
    MENU_ACTION_SETTINGS_COLORS,

    /* Help Menu Actions */
    MENU_ACTION_HELP_SHORTCUTS,
    MENU_ACTION_HELP_KEY_MGMT,
    MENU_ACTION_HELP_EDITOR_CRYPTO,
    MENU_ACTION_HELP_CLI_GUIDE,
    MENU_ACTION_HELP_ABOUT
} ui_menu_action_t;

/**
 * @brief Structure representing a single selectable item inside a dropdown menu.
 */
typedef struct {
    const char *label;           /**< Display text for the item */
    char hotkey_char;            /**< Character within label to highlight and trigger */
    const char *shortcut;        /**< Keyboard shortcut hint (e.g. "Ctrl+N") */
    ui_menu_action_t action_id;  /**< Action dispatched when activated */
    bool is_separator;           /**< True if this entry is a horizontal divider line */
    bool is_enabled;             /**< True if the item is clickable/selectable */
} ui_menu_item_t;

/**
 * @brief Structure representing a top-level dropdown menu.
 */
typedef struct {
    const char *title;           /**< Menu header title (e.g., "File", "Settings") */
    char first_letter;           /**< Unique first letter for Alt+<Letter> hotkey */
    int x_pos;                   /**< Column coordinate where menu title begins on row 0 */
    int bar_width;               /**< Display-column width of clickable title cell on row 0 */
    int drop_x;                  /**< Clamped left column of open dropdown box */
    int width;                   /**< Rendered width of dropdown window */
    int item_count;              /**< Number of items currently in dropdown */
    ui_menu_item_t items[UI_MENU_MAX_ITEMS]; /**< Item entries */
} ui_menu_t;

/**
 * @brief Structure tracking the state and active selection of the menu bar.
 */
typedef struct {
    int menu_count;              /**< Total count of registered top menus */
    ui_menu_t menus[UI_MENU_MAX_MENUS]; /**< Top-level menu list */
    bool is_active;              /**< True if menu bar or dropdown is focused */
    int active_menu_idx;         /**< Currently highlighted menu (0..menu_count-1) */
    int active_item_idx;         /**< Currently highlighted item inside active menu */
} ui_menu_bar_t;

/**
 * @brief Initialize the global menu bar and populate standard menus.
 */
void ui_menu_init(void);

/**
 * @brief Check whether the menu bar is currently active/open.
 *
 * @return true if active, false if user is in main workspace.
 */
bool ui_menu_is_active(void);

/**
 * @brief Retrieve the index of the currently active top-level menu.
 *
 * @return Active menu index (0..menu_count-1).
 */
int ui_menu_get_active_index(void);

/**
 * @brief Open or toggle the menu bar.
 *
 * @param[in] menu_index Index of menu to open (0..N-1) or -1 to activate first.
 */
void ui_menu_activate(int menu_index);

/**
 * @brief Close and deactivate the menu bar.
 */
void ui_menu_deactivate(void);

/**
 * @brief Compute screen X coordinates and widths for all top-bar menus and dropdowns.
 *
 * @param[in] term_cols Current terminal column width.
 */
void ui_menu_compute_positions(int term_cols);

/**
 * @brief Process a keyboard input event through the menu system.
 *
 * Handles F9/Ctrl+T, F10/F12/Ctrl+Q, F1/Ctrl+G, Alt+letter hotkeys, arrows,
 * Enter, and Esc.
 *
 * @param[in] ch Keystroke code from getch().
 * @return Dispatched action identifier, or MENU_ACTION_NONE if handled internally.
 */
ui_menu_action_t ui_menu_handle_key(int ch);

/**
 * @brief Process a mouse click event on the top menu bar or open dropdown menu.
 *
 * Clicking a top-bar menu title opens (or toggles closed) its dropdown.
 * Clicking an enabled item inside an open dropdown executes that menu choice.
 * Clicking outside an open dropdown dismisses the menu.
 *
 * @param[in]  mouse_x       0-based screen column of mouse event.
 * @param[in]  mouse_y       0-based screen row of mouse event.
 * @param[in]  bstate        ncurses MEVENT button state bitmask.
 * @param[out] out_consumed  Receives true if the menu consumed the mouse event.
 * @return Dispatched action identifier if a menu item was clicked, else MENU_ACTION_NONE.
 */
ui_menu_action_t ui_menu_handle_mouse(int mouse_x, int mouse_y,
                                      mmask_t bstate, bool *out_consumed);

/**
 * @brief Render the top menu bar, application title/version, and active dropdown.
 *
 * @param[in] layout Pointer to active layout geometry.
 */
void ui_menu_render(const ui_layout_t *layout);

#endif /* GT_UI_MENU_H */
