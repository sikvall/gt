# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Renamed documentation files to standard `.md` extension (`PROJECT.md`, `README.md`, `CHANGELOG.md`).
- Internationalisation (i18n) and localisation (l10n) framework:
  - Header in `src/i18n.h` defining `_()` and `N_()` translation macros, `LOCALEDIR`, and `i18n_init()`.
  - Translation directory `po/` with `po/POTFILES.in` tracking translatable source files.
  - GNU `./configure` support for `--localedir` path customization.
  - Core architectural specification in `PROJECT.md`.
- Portable GNU `./configure` script and `Makefile.in` supporting `all`, `install`, `uninstall`, `clean`, `distclean`, `check`, and `dist` targets across all major Linux distributions back to 2020.
- Keybinding redesign:
  - F9 (and `Ctrl+T`) assigned to activate top menu bar.
  - F10 and F12 (along with `Ctrl+Q` and `Alt+X`) assigned to quit application cleanly.
  - F11 reserved and ignored to prevent conflicts with desktop window manager fullscreen toggles.
  - F1 (and `Ctrl+G`) assigned to help.
  - Byobu/terminal multiplexer Ctrl-key equivalents for all function key actions.
- Borland-inspired UI specification (blue desktop, cyan/gray bars, red/yellow hotkeys).
- Top menu bar with app name, version header, and unique first-letter menus (`File`, `Edit`, `Keys`, `Crypto`, `Settings`, `Help`).
- Bottom status bar for tracking operation results and resolution state badges.
- Dynamic screen scaling rules with 80x24 full-feature baseline.
- Modular GPG CLI subprocess backend with educational command preview.
- Developer continuity notes, roadmap milestones, and current project status in `PROJECT`.
- Coding and documentation standards documented in `PROJECT` (strict Doxygen annotations, liberal inline comments).
- Initial project README with feature set and technical requirements.
- Standard project directory layout (`bin/`, `src/`, `lib/`, `dist/`).
- Build and version header in `src/version.h` starting at `0.1.0 (unrel)` with complete Doxygen annotations.
- `.gitignore` rules for binaries, build artifacts, and distribution archives.
