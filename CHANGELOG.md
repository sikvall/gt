# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Dedicated educational GPG Command Line Bar on the row immediately above the status line (`LINES - 2`, `GPG $ ...`) automatically showing every executed `gpg` command and pipeline in real time via a decoupled runner observer hook.
- Comprehensive multi-topic Built-in Help System (`src/ui/help_view.h`, `src/ui/help_view.c`) accessible via `F1` / `Ctrl+G` or the `Help` menu, covering Keyboard Shortcuts & Screen Layout, Key Management & File Dialog navigation, Educational GPG CLI Reference, and an About dialog.
- Command-line flags `--help` (`-h`) and `--version` (`-V` / `-v`) in `src/main.c`.
- Complete nroff/groff manual page `gt.1` (`man 1 gt`), integrated into `make install`, `make uninstall`, `make dist`, and `make check` (`groff -ww` validation), kept strictly synchronized with built-in help.
- Complete GPG Key Management System supporting all 7 core operations:
  1. Key creation with batch non-blocking generation (`gt_ops_create_key`).
  2. Key import from local files (`gt_ops_import_key`).
  3. Trust level assignment (`gt_ops_set_trust`).
  4. Public and secret key export in ASCII armored format (`gt_ops_export_key`).
  5. Key signing with local secret keys (`gt_ops_sign_key`).
  6. Key deletion for secret and public keys (`gt_ops_delete_key`).
  7. Revocation certificate generation (`gt_ops_revoke_key`).
- Borland Turbo Vision modal File Dialog (`gt_file_dialog_show`):
  - Directory navigation with parent `[..]` support.
  - Glob filtering (`fnmatch`), filename input field, and `[Open]`/`[Save]` and `[Cancel]` buttons.
- Interactive Keyring Table View (`gt_key_view_render`):
  - Displays public/secret key status, Key ID, UID, creation, expiration, and trust levels.
  - Details pane displaying primary fingerprint, capabilities (`[C][S][E][A]`), and subkeys.
  - Educational real-time CLI command bar and command preview modal.
- Subprocess multiplexer (`src/gpg/gpg_runner.c`) managing non-blocking pipes, status-fd 3, and avoiding descriptor collisions.
- Parser for machine-readable GPG colon records (`--with-colons`) into strongly-typed `gt_keyring_t` models.
- Comprehensive test suite in `tests/test_main.c` (`make check`):
  - Key model and keyring container tests.
  - Colon parser unit tests.
  - Command builder unit tests.
  - End-to-end integration tests using an isolated temporary `GNUPGHOME` verifying all 7 key operations (100% pass rate).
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
- Developer continuity notes, roadmap milestones, and current project status in `PROJECT.md`.
- Coding and documentation standards documented in `PROJECT.md` (strict Doxygen annotations, liberal inline comments).
- Initial project README with feature set and technical requirements.
- Standard project directory layout (`bin/`, `src/`, `lib/`, `dist/`).
- Build and version header in `src/version.h` starting at `0.1.0 (unrel)` with complete Doxygen annotations.
- `.gitignore` rules for binaries, build artifacts, and distribution archives.
