/**
 * @file colors.h
 * @brief UEI-tema color scheme (default), form field widgets, and theme engine.
 *
 * Adopts the signature UEI-tema palette (from UEI-Logg) as the default theme:
 * deep navy blue workspace (256-color 17), bright sun-yellow text (221),
 * forest-green borders (29), warm amber/gold active frames (178), chalk-white
 * titles (255), warm orange on ocean-blue selection bars (208 on 24), distinct
 * recessed input fields, and silver-gray top menu bar (250) with vivid red
 * hotkeys (196). Also provides shared dialog helpers for colon-aligned
 * right-justified labels, visual fields, and [ OK ] / [ Cancel ] buttons.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_COLORS_H
#define GT_UI_COLORS_H

#include <curses.h>
#include <stdbool.h>

/**
 * @brief Available built-in color themes (UEI-tema is index 0 / default).
 */
typedef enum {
    UI_THEME_UEI = 0,           /**< UEI-tema (Navy, Sun-Yellow, Forest Green, Amber) */
    UI_THEME_TURBO_PASCAL = 1,  /**< Classic Borland Turbo Pascal / MC Default */
    UI_THEME_NORD_FROST = 2,    /**< Arktisk Natt (Nord Frost slate & ice cyan) */
    UI_THEME_FIELD_DAY = 3,     /**< Field Day (Vintage Radio / Gruvbox amber) */
    UI_THEME_SOLARIZED = 4,     /**< Solarized Dark (Deep ocean & cyan) */
    UI_THEME_DRACULA = 5,       /**< Dracula (Neon violet, cyan & pink) */
    UI_THEME_MILITARY = 6,      /**< Militärradio (Tactical olive, khaki & brass) */
    UI_THEME_AMBER_CRT = 7,     /**< Ambra (Retro monochrome orange CRT) */
    UI_THEME_COUNT = 8          /**< Total number of selectable themes */
} ui_theme_id_t;

/**
 * @brief Semantic color pair identifiers used across all TUI components.
 */
typedef enum {
    UI_COLOR_PAIR_DEFAULT = 0,       /**< Terminal default pair */
    UI_COLOR_PAIR_DESKTOP = 1,       /**< Main workspace background & text */
    UI_COLOR_PAIR_MENUBAR = 2,       /**< Top menu bar & dropdown surface */
    UI_COLOR_PAIR_MENU_HOTKEY = 3,   /**< Highlighted access letter on menu bar */
    UI_COLOR_PAIR_MENU_SEL = 4,      /**< Selected row / menu item (warm orange on ocean blue) */
    UI_COLOR_PAIR_MENU_SEL_HK = 5,   /**< Hotkey on selected menu item */
    UI_COLOR_PAIR_STATUS = 6,        /**< Bottom status line surface & text */
    UI_COLOR_PAIR_STATUS_KEY = 7,    /**< Function key badges in status line */
    UI_COLOR_PAIR_STATUS_WARN = 8,   /**< Warning / error badge in status line */
    UI_COLOR_PAIR_WINDOW = 9,        /**< Dialog & table interior surface */
    UI_COLOR_PAIR_BORDER = 10,       /**< Inactive / section box border (forest green) */
    UI_COLOR_PAIR_APP_TITLE = 11,    /**< Application brand badge on top menu bar */
    UI_COLOR_PAIR_CMDBAR = 12,       /**< Educational GPG command line bar text */
    UI_COLOR_PAIR_CMDBAR_LBL = 13,   /**< 'GPG $' prompt badge on command bar */
    UI_COLOR_PAIR_KEY_TAGGED = 14,   /**< Multi-selected [*] key row */
    UI_COLOR_PAIR_BORDER_ACTIVE = 15,/**< Focused modal / active box border (amber/gold) */
    UI_COLOR_PAIR_TITLE = 16,        /**< Framed window titles & table headers (chalk white) */
    UI_COLOR_PAIR_LABEL = 17,        /**< Field labels & accents (sun-yellow) */
    UI_COLOR_PAIR_FIELD_ACT = 18,    /**< Focused input field (warm orange on dark slate) */
    UI_COLOR_PAIR_STATUS_OK = 19,    /**< Success indicator on status bar (forest/phosphor green) */
    UI_COLOR_PAIR_FIELD_INACT = 20   /**< Unfocused input field (distinct recessed background) */
} ui_color_pair_t;

/**
 * @brief Initialize color support and activate the default UEI-tema palette.
 *
 * @return true if terminal supports colors, false if monochrome.
 */
bool ui_colors_init(void);

/**
 * @brief Apply one of the built-in color themes by identifier.
 *
 * @param[in] theme Theme enum identifier (defaults to UI_THEME_UEI if out of range).
 */
void ui_colors_apply_theme(ui_theme_id_t theme);

/**
 * @brief Retrieve the currently active color theme identifier.
 *
 * @return Active ui_theme_id_t.
 */
ui_theme_id_t ui_colors_get_theme(void);

/**
 * @brief Retrieve the human-readable display name of a theme.
 *
 * @param[in] theme Theme enum identifier.
 * @return Null-terminated static theme name, or NULL if invalid.
 */
const char *ui_colors_get_theme_name(ui_theme_id_t theme);

/**
 * @brief Draw a UEI-styled framed box with active/inactive border and title.
 *
 * @param[in] y          Top row of box.
 * @param[in] x          Left column of box.
 * @param[in] h          Height in rows.
 * @param[in] w          Width in columns.
 * @param[in] title      Optional header title string (may be NULL).
 * @param[in] is_active  True for active focus border (amber/gold), false for standard.
 */
void ui_draw_framed_box(int y, int x, int h, int w, const char *title, bool is_active);

/**
 * @brief Draw a right-justified field keyword aligned so its ':' lands at @p colon_x.
 *
 * Ensures stacked dialog rows ("Real Name:", "Email:", "Expires:") align
 * vertically on the ':' character.
 *
 * @param[in] y        Screen row.
 * @param[in] colon_x  Exact screen column where ':' is placed.
 * @param[in] keyword  Label text without trailing ':' (e.g. "Real Name").
 */
void ui_draw_field_label(int y, int colon_x, const char *keyword);

/**
 * @brief Draw a left-justified text input field with a distinct visual background.
 *
 * Uses UI_COLOR_PAIR_FIELD_ACT when @p focused is true and
 * UI_COLOR_PAIR_FIELD_INACT when unfocused so fields always stand out visually
 * from the dialog window background.
 *
 * @param[in] y        Screen row.
 * @param[in] field_x  Left screen column of the field (typically colon_x + 2).
 * @param[in] field_w  Total width of the visual field box in columns.
 * @param[in] value    Current UTF-8 string value (may be NULL).
 * @param[in] focused  True if this field currently holds keyboard focus.
 * @param[in] masked   True to mask characters with '*' (for passphrases).
 */
void ui_draw_text_field(int y, int field_x, int field_w,
                        const char *value, bool focused, bool masked);

/**
 * @brief Draw a left-justified `< option >` cycle selector field with distinct background.
 *
 * @param[in] y        Screen row.
 * @param[in] field_x  Left screen column of the field (typically colon_x + 2).
 * @param[in] field_w  Total width of the visual field box in columns.
 * @param[in] value    Current option label (rendered as "< value >").
 * @param[in] focused  True if this selector currently holds keyboard focus.
 */
void ui_draw_selector_field(int y, int field_x, int field_w,
                            const char *value, bool focused);

/**
 * @brief Draw a left-justified `[x] Label` / `[ ] Label` checkbox widget.
 *
 * Uses UI_COLOR_PAIR_FIELD_ACT when @p focused is true,
 * UI_COLOR_PAIR_KEY_TAGGED when @p checked is true and unfocused, and
 * UI_COLOR_PAIR_FIELD_INACT when unchecked and unfocused.
 *
 * @param[in] y        Screen row.
 * @param[in] x        Left screen column of the checkbox box.
 * @param[in] w        Total width of the visual checkbox box in columns.
 * @param[in] label    Human-readable checkbox caption.
 * @param[in] checked  True if checked (`[x]`), false if unchecked (`[ ]`).
 * @param[in] focused  True if this checkbox currently holds keyboard focus.
 */
void ui_draw_checkbox(int y, int x, int w, const char *label,
                      bool checked, bool focused);

/**
 * @brief Render centered `[ OK ]` and `[ Cancel ]` buttons at the bottom of a dialog.
 *
 * @param[in]  y             Screen row for buttons.
 * @param[in]  win_x         Left column of parent dialog.
 * @param[in]  win_w         Width of parent dialog.
 * @param[in]  ok_label      Label for confirm button (NULL defaults to "[   OK   ]").
 * @param[in]  cancel_label  Label for cancel button (NULL defaults to "[ Cancel ]").
 * @param[in]  active_btn    0 if OK focused, 1 if Cancel focused, -1 if neither focused.
 * @param[out] out_ok_x      Optional pointer receiving X start of OK button.
 * @param[out] out_cancel_x  Optional pointer receiving X start of Cancel button.
 */
void ui_draw_ok_cancel_buttons(int y, int win_x, int win_w,
                               const char *ok_label, const char *cancel_label,
                               int active_btn, int *out_ok_x, int *out_cancel_x);

/**
 * @brief Show interactive modal dialog to preview and choose a color theme.
 */
void ui_colors_show_selector(void);

/**
 * @brief Display a multi-line, word-wrapped, scrollable diagnostic/result modal.
 *
 * Preserves all newline breaks and wraps long GPG stderr / diagnostic lines
 * across a scrollable recessed text viewport so error details are never
 * truncated, alongside the wrapped GPG CLI command and an [ OK ] button.
 *
 * @param[in] title     Modal frame title.
 * @param[in] is_good   True for green success headline, false for red/warn error headline.
 * @param[in] headline  Short summary banner line.
 * @param[in] detail    Full multi-line detail / GPG stderr text (may be NULL).
 * @param[in] cmd_str   Optional executed GPG CLI command string (may be NULL).
 */
void ui_show_result_modal(const char *title, bool is_good,
                          const char *headline, const char *detail,
                          const char *cmd_str);

#endif /* GT_UI_COLORS_H */
