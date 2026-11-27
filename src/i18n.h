/**
 * @file i18n.h
 * @brief Internationalisation (i18n) and localisation (l10n) subsystem.
 *
 * Provides translation macros (_() and N_()), locale initialization, and
 * GNU gettext domain binding to support multilingual user interfaces.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_I18N_H
#define GT_I18N_H

#include <locale.h>

#ifndef LOCALEDIR
/**
 * @def LOCALEDIR
 * @brief Default system directory for compiled binary message catalogs (.mo).
 */
#define LOCALEDIR "/usr/local/share/locale"
#endif

#ifdef ENABLE_NLS
# include <libintl.h>
/**
 * @def _(String)
 * @brief Translates user-facing string through current gettext domain.
 */
# define _(String) gettext(String)

/**
 * @def gettext_noop(String)
 * @brief Marks static strings for translation extraction without runtime lookup.
 */
# define gettext_noop(String) (String)

/**
 * @def N_(String)
 * @brief Shorthand for gettext_noop for static arrays and tables.
 */
# define N_(String) gettext_noop(String)

#else /* !ENABLE_NLS */

/**
 * @def _(String)
 * @brief Passthrough identity macro when native language support is disabled.
 */
# define _(String) (String)

/**
 * @def N_(String)
 * @brief Passthrough identity macro for static strings.
 */
# define N_(String) (String)

/**
 * @def textdomain(Domain)
 * @brief Stub for textdomain when gettext is disabled.
 */
# define textdomain(Domain) ((char *)(Domain))

/**
 * @def bindtextdomain(Domain, Directory)
 * @brief Stub for bindtextdomain when gettext is disabled.
 */
# define bindtextdomain(Domain, Directory) ((char *)(Directory))

#endif /* ENABLE_NLS */

/**
 * @brief Initialize locale environment and message domain binding.
 *
 * Activates system locale from user environment (LC_ALL/LANG), ensures
 * UTF-8 wide character encoding, and binds the translation catalog domain.
 */
static inline void i18n_init(void)
{
    /* Activate environment locale settings (e.g. sv_SE.UTF-8, de_DE.UTF-8) */
    setlocale(LC_ALL, "");

#ifdef ENABLE_NLS
    /* Bind application domain to installed locale catalog directory */
    bindtextdomain("gt", LOCALEDIR);
    textdomain("gt");
#endif
}

#endif /* GT_I18N_H */
