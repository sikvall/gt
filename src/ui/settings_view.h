/**
 * @file settings_view.h
 * @brief Interactive Settings dialog backed by ~/.config/gt/settings.
 *
 * Allows configuring the GPG executable path, keyserver URL, color theme,
 * editor default wrap column, default buffer format (.txt/.md), and default
 * ASCII armor setting, persisting changes immediately as key=value pairs.
 *
 * @author Anders Sikvall
 * @date 2026-11-28
 */

#ifndef GT_UI_SETTINGS_VIEW_H
#define GT_UI_SETTINGS_VIEW_H

/**
 * @brief Open the interactive Settings modal dialog.
 *
 * @param[in] initial_focus Initial field index (0=GPG Path, 1=Keyserver,
 *                          2=Color Theme, 3=Wrap Column, 4=Default .md, 5=Armor).
 */
void gt_settings_show(int initial_focus);

#endif /* GT_UI_SETTINGS_VIEW_H */
