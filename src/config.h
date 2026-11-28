/**
 * @file config.h
 * @brief Persistent key=value user configuration for gt (~/.config/gt/settings).
 *
 * Manages loading, saving, and runtime access to user preferences including
 * the GPG executable path, keyserver URL, color theme, editor wrap column,
 * default editor format (.txt vs .md), and default armor setting.
 *
 * @author Anders Sikvall
 * @date 2026-11-28
 */

#ifndef GT_CONFIG_H
#define GT_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Runtime user configuration structure persisted in ~/.config/gt/settings.
 */
typedef struct {
    char gpg_path[512];     /**< Path or name of GnuPG executable (default: "gpg") */
    char keyserver[256];    /**< Default keyserver URL (default: "hkps://keys.openpgp.org") */
    int theme;              /**< Active ui_theme_id_t index (default: 0 = UEI-tema) */
    int wrap_col;           /**< Default editor auto-wrap column (default: 78; 0 = off) */
    bool markdown_default;  /**< True to default new buffers to .md, false for .txt */
    bool default_armor;     /**< True to default exports/encryption to ASCII armor */
} gt_config_t;

/**
 * @brief Populate a configuration struct with factory default values.
 *
 * @param[out] cfg Configuration struct to initialize.
 */
void gt_config_defaults(gt_config_t *cfg);

/**
 * @brief Retrieve a mutable pointer to the global active configuration singleton.
 *
 * @return Pointer to the global gt_config_t instance.
 */
gt_config_t *gt_config_get(void);

/**
 * @brief Resolve the default settings file path (~/.config/gt/settings).
 *
 * Honors $XDG_CONFIG_HOME if set; otherwise uses $HOME/.config/gt/settings.
 *
 * @param[out] out_path Destination buffer.
 * @param[in]  cap      Capacity of out_path.
 * @return true if a valid path was constructed, false if $HOME is unavailable.
 */
bool gt_config_get_path(char *out_path, size_t cap);

/**
 * @brief Load key=value settings from a specific file path into @p cfg.
 *
 * Starts from defaults and overrides any recognized keys found in the file.
 *
 * @param[in]  filepath Path to settings file.
 * @param[out] cfg      Destination configuration struct.
 * @return true if the file existed and was parsed, false otherwise (defaults kept).
 */
bool gt_config_load_path(const char *filepath, gt_config_t *cfg);

/**
 * @brief Save @p cfg as key=value pairs to a specific file path.
 *
 * @param[in] filepath Destination file path.
 * @param[in] cfg      Configuration struct to serialize.
 * @return true on success, false on I/O error.
 */
bool gt_config_save_path(const char *filepath, const gt_config_t *cfg);

/**
 * @brief Load settings from the default ~/.config/gt/settings into the global config.
 *
 * @return true if loaded from disk, false if defaults were used.
 */
bool gt_config_load(void);

/**
 * @brief Save the global configuration to ~/.config/gt/settings (creating ~/.config/gt).
 *
 * @return true on success, false on error.
 */
bool gt_config_save(void);

#endif /* GT_CONFIG_H */
