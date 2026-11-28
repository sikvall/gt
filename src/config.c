/**
 * @file config.c
 * @brief Implementation of persistent key=value configuration (~/.config/gt/settings).
 *
 * @author Anders Sikvall
 * @date 2026-11-28
 */

#include "config.h"
#include "ui/colors.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static gt_config_t s_cfg;
static bool s_cfg_init = false;

void gt_config_defaults(gt_config_t *cfg)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->gpg_path, sizeof(cfg->gpg_path), "gpg");
    snprintf(cfg->keyserver, sizeof(cfg->keyserver), "hkps://keys.openpgp.org");
    cfg->theme = (int)UI_THEME_UEI;
    cfg->wrap_col = 78;
    cfg->markdown_default = false;
    cfg->default_armor = true;
}

gt_config_t *gt_config_get(void)
{
    if (!s_cfg_init) {
        gt_config_defaults(&s_cfg);
        s_cfg_init = true;
    }
    return &s_cfg;
}

bool gt_config_get_path(char *out_path, size_t cap)
{
    if (!out_path || cap < 32) return false;

    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] != '\0') {
        int n = snprintf(out_path, cap, "%s/gt/settings", xdg);
        return (n > 0 && (size_t)n < cap);
    }

    const char *home = getenv("HOME");
    if (!home || home[0] == '\0') {
        return false;
    }
    int n = snprintf(out_path, cap, "%s/.config/gt/settings", home);
    return (n > 0 && (size_t)n < cap);
}

/**
 * @brief Ensure parent directories for @p filepath exist (mode 0700).
 */
static void ensure_parent_dirs(const char *filepath)
{
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s", filepath);
    for (char *p = tmp + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0700);
            *p = '/';
        }
    }
}

/**
 * @brief Trim leading and trailing ASCII whitespace in place.
 */
static char *trim_ws(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

bool gt_config_load_path(const char *filepath, gt_config_t *cfg)
{
    if (!cfg) return false;
    gt_config_defaults(cfg);
    if (!filepath || filepath[0] == '\0') return false;

    FILE *fp = fopen(filepath, "r");
    if (!fp) {
        return false;
    }

    char line[1024];
    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p = trim_ws(line);
        if (*p == '\0' || *p == '#' || *p == ';') {
            continue;
        }
        char *eq = strchr(p, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char *key = trim_ws(p);
        char *val = trim_ws(eq + 1);

        if (strcmp(key, "gpg_path") == 0 && val[0] != '\0') {
            snprintf(cfg->gpg_path, sizeof(cfg->gpg_path), "%s", val);
        } else if (strcmp(key, "keyserver") == 0 && val[0] != '\0') {
            snprintf(cfg->keyserver, sizeof(cfg->keyserver), "%s", val);
        } else if (strcmp(key, "theme") == 0) {
            int t = atoi(val);
            if (t >= 0 && t < UI_THEME_COUNT) {
                cfg->theme = t;
            }
        } else if (strcmp(key, "wrap_col") == 0) {
            int w = atoi(val);
            if (w <= 0) cfg->wrap_col = 0;
            else if (w < 20) cfg->wrap_col = 20;
            else if (w > 500) cfg->wrap_col = 500;
            else cfg->wrap_col = w;
        } else if (strcmp(key, "markdown_default") == 0) {
            cfg->markdown_default = (strcmp(val, "1") == 0 ||
                                     strcmp(val, "true") == 0 ||
                                     strcmp(val, "yes") == 0);
        } else if (strcmp(key, "default_armor") == 0) {
            cfg->default_armor = (strcmp(val, "1") == 0 ||
                                  strcmp(val, "true") == 0 ||
                                  strcmp(val, "yes") == 0);
        }
    }

    fclose(fp);
    return true;
}

bool gt_config_save_path(const char *filepath, const gt_config_t *cfg)
{
    if (!filepath || filepath[0] == '\0' || !cfg) {
        return false;
    }

    ensure_parent_dirs(filepath);

    FILE *fp = fopen(filepath, "w");
    if (!fp) {
        return false;
    }

    fprintf(fp, "# gt configuration file (key=value)\n");
    fprintf(fp, "gpg_path=%s\n", cfg->gpg_path[0] ? cfg->gpg_path : "gpg");
    fprintf(fp, "keyserver=%s\n", cfg->keyserver[0] ? cfg->keyserver : "hkps://keys.openpgp.org");
    fprintf(fp, "theme=%d\n", cfg->theme);
    fprintf(fp, "wrap_col=%d\n", cfg->wrap_col);
    fprintf(fp, "markdown_default=%d\n", cfg->markdown_default ? 1 : 0);
    fprintf(fp, "default_armor=%d\n", cfg->default_armor ? 1 : 0);

    bool ok = (ferror(fp) == 0);
    fclose(fp);
    return ok;
}

bool gt_config_load(void)
{
    gt_config_t *cfg = gt_config_get();
    char path[600];
    if (!gt_config_get_path(path, sizeof(path))) {
        return false;
    }
    return gt_config_load_path(path, cfg);
}

bool gt_config_save(void)
{
    const gt_config_t *cfg = gt_config_get();
    char path[600];
    if (!gt_config_get_path(path, sizeof(path))) {
        return false;
    }
    return gt_config_save_path(path, cfg);
}
