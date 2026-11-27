/**
 * @file colors.c
 * @brief Implementation of Borland-style color definitions.
 *
 * Sets up ncurses color pairs to recreate the iconic Borland Turbo Vision look:
 * dark blue workspace, light cyan/gray menu and status banners, dark terminal
 * command line strip above the status bar, and accented hotkeys.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "ui/colors.h"

bool ui_colors_init(void)
{
    /* Verify whether the current terminal supports color */
    if (!has_colors()) {
        return false;
    }

    start_color();

    /* Use default background/foreground when possible */
    use_default_colors();

    /*
     * Pair 1: Desktop Workspace
     * White foreground text on Classic Borland Blue background.
     */
    init_pair(UI_COLOR_PAIR_DESKTOP, COLOR_WHITE, COLOR_BLUE);

    /*
     * Pair 2: Menu Bar & Dropdown Surface
     * Black text on Cyan/Light gray surface.
     */
    init_pair(UI_COLOR_PAIR_MENUBAR, COLOR_BLACK, COLOR_CYAN);

    /*
     * Pair 3: Menu Hotkeys
     * Bright Red text on Cyan/Light gray surface for highlighted access letters.
     */
    init_pair(UI_COLOR_PAIR_MENU_HOTKEY, COLOR_RED, COLOR_CYAN);

    /*
     * Pair 4: Selected Menu Item
     * White text on Blue background (inverted highlight).
     */
    init_pair(UI_COLOR_PAIR_MENU_SEL, COLOR_WHITE, COLOR_BLUE);

    /*
     * Pair 5: Selected Menu Item Hotkey
     * Yellow text on Blue background to retain hotkey contrast when selected.
     */
    init_pair(UI_COLOR_PAIR_MENU_SEL_HK, COLOR_YELLOW, COLOR_BLUE);

    /*
     * Pair 6: Bottom Status Bar
     * Black text on Cyan/Light gray background.
     */
    init_pair(UI_COLOR_PAIR_STATUS, COLOR_BLACK, COLOR_CYAN);

    /*
     * Pair 7: Status Bar Function Keys
     * Red/Yellow text on Cyan for key highlights (e.g., F9, F10, F1).
     */
    init_pair(UI_COLOR_PAIR_STATUS_KEY, COLOR_RED, COLOR_CYAN);

    /*
     * Pair 8: Status Bar Warning Indicator
     * White bold on Red background for alerts or degraded mode notices.
     */
    init_pair(UI_COLOR_PAIR_STATUS_WARN, COLOR_WHITE, COLOR_RED);

    /*
     * Pair 9: Standard Dialog / Window
     * Black text on White/Gray surface.
     */
    init_pair(UI_COLOR_PAIR_WINDOW, COLOR_BLACK, COLOR_WHITE);

    /*
     * Pair 10: Borders and Window Frames
     * Cyan foreground on Blue background for subtle window framing.
     */
    init_pair(UI_COLOR_PAIR_BORDER, COLOR_CYAN, COLOR_BLUE);

    /*
     * Pair 11: Top Menu Application Title
     * Bold Blue on Cyan for application brand visibility.
     */
    init_pair(UI_COLOR_PAIR_APP_TITLE, COLOR_BLUE, COLOR_CYAN);

    /*
     * Pair 12: Educational GPG Command Line Bar (row above status bar)
     * Crisp White terminal command text on Black background.
     */
    init_pair(UI_COLOR_PAIR_CMDBAR, COLOR_WHITE, COLOR_BLACK);

    /*
     * Pair 13: Educational GPG Command Line Bar Prompt Prefix
     * Bright Yellow prompt label on Black background.
     */
    init_pair(UI_COLOR_PAIR_CMDBAR_LBL, COLOR_YELLOW, COLOR_BLACK);

    return true;
}
