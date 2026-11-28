# Project Overview & Purpose

The purpose of this project is to build a modern, intuitive Text User Interface (TUI) for GPG (GNU Privacy Guard) to make cryptographic workflows simpler, faster, and less error-prone than standard command-line usage.

In addition to easing day-to-day operations, **a core objective of `gt` is educational**: to teach the user how to master GPG on the command line. For any action performed in the TUI (such as listing keys, encrypting, decrypting, importing, or editing trust), `gt` can display and log the exact `gpg` command-line invocation that produces those results.

---

## Developer & AI Context / Continuity Notes

> **Notice for Future Agents & Contributors:**
> - **Build System & Portability**:
>   - Standard GNU `./configure` script + `Makefile.in` -> `Makefile`.
>   - Broad compatibility: Must compile cleanly on all major Linux distributions (Ubuntu 20.04+, Debian 10+, RHEL/CentOS 8+, Fedora, Arch, openSUSE) dating back to at least 2020.
>   - Targets: `all`, `install`, `uninstall`, `clean`, `distclean`, `check`, `dist`.
> - **Keybinding Architecture**:
>   - **F9** (or **Ctrl+T**): Toggle / activate Top Menu Bar.
>   - **F10** & **F12** (or **Ctrl+Q**, **Alt+X**): Quit application.
>   - **F11**: **RESERVED** — Never bind F11 because it is widely bound to toggle window fullscreen in Linux desktop environments (GNOME, XFCE, KDE, Sway).
>   - **F1** (or **Ctrl+G**): Open Help / Shortcut reference.
>   - **Byobu / Terminal Multiplexer Rule**: Every function key (F-key) MUST have a corresponding **Ctrl-key alternative** so users inside Byobu, tmux, or screen can operate the TUI without multiplexer key conflicts.
>   - **Direct Menu Access**: `ALT + First Letter` opens the specific menu directly (e.g. `Alt+F` for File, `Alt+S` for Settings).
>   - **Strict Menu Letter Rule**: No two menus may start with the same first letter (ordered left-to-right):
>     - **F**ile (`Alt+F`): New Message, Open File, Save Message, Encrypt File, Decrypt File, Sign File, Verify File Signature, Command Log, Exit
>     - **M**essage (`Alt+M`): Encrypt Message, Decrypt Message, Sign Message, Verify Sign
>     - **K**eys (`Alt+K`)
>     - **S**ettings (`Alt+S`)
>     - **H**elp (`Alt+H`)
> - **UI Design, Dialog Forms & Color Scheme**:
>   - **UEI-tema Default Theme** (ported from `sikvall/UEI-Logg`): 256-color Deep Navy workspace (`17`), Bright Sun-Yellow text (`221`), Forest Green section borders (`29`), Amber/Gold active frames (`178`), Crisp Chalk-White titles (`255`), Warm Orange (`208`) on Ocean Blue (`24`) selection bars, recessed Charcoal (`235`/`237`) input fields (`UI_COLOR_PAIR_FIELD_INACT` / `UI_COLOR_PAIR_FIELD_ACT`), and Silver-Gray top bar (`250`) with Vivid Red hotkeys (`196`).
>   - **Dialog Form Alignment Standard**: Stacked `Keyword: <FIELD>` rows MUST right-justify keywords so the `:` aligns vertically (`ui_draw_field_label`), left-justify `<FIELD>` with a distinct visual background (`ui_draw_text_field` / `ui_draw_selector_field`), support `Tab` forward and `Shift+Tab` (`KEY_BTAB`) backward, and render `[ OK ]` and `[ Cancel ]` buttons at the bottom (`ui_draw_ok_cancel_buttons`).
>   - **Mouse Support**: Full click hit-testing on top-bar menus, pull-down menu items, bottom status-bar shortcuts, and Key Manager rows/actions.
>   - **UTF-8 Column Alignment**: Always use `gt_utf8_display_width()` / `gt_utf8_format_col()` (`src/ui/utf8_util.h`) instead of byte-based `strlen` / `printf("%-N.Ns")` when aligning columns containing multi-byte or wide UTF-8 characters (e.g., `Täpp`, `Åke`, `Öberg`, CJK).
>   - **Top Menu Bar**: Displays application name and version (e.g., `gt 0.1.0 (unrel)`) on the left, followed by top-level menus.
>   - **Live GPG Command Line Bar**: Dedicated row immediately above the status line (`LINES - 2`, prefixed with `GPG $`) displaying the latest executed `gpg` command line (or shell pipeline) in real time so users learn GPG CLI usage.
>   - **Bottom Status Line**: Dedicated bottom row (`LINES - 1`) displaying the result/status of the last operation, alongside keyboard hints when space permits.
>   - **Scalability & Geometry**:
>     - Baseline full-featured terminal resolution is **80x24**.
>     - Under 80x24, degraded mode activates: secondary panes and hints are hidden or collapsed to preserve core operability.
> - **Documentation & Help Synchronization Rule**:
>   - Always keep the nroff/groff manual page ([gt.1](file:///home/anders/gt/gt.1)) and the built-in Help System ([src/ui/help_view.c](file:///home/anders/gt/src/ui/help_view.c)) strictly in sync whenever features, menus, keybindings, or GPG operations are added or updated.
> - **Coding Style & Structure**:
>   - Keep source code modular with clear separation of concerns (CLI builder, parser, process runner, UI views, data models).
>   - Every source file (`.c` and `.h`) must begin with a comprehensive **Doxygen file header block** (`@file`, `@brief`, `@author`, `@date`).
>   - All functions, structs, enums, macros, and public interfaces must have Doxygen docblocks (`@param`, `@return`, `@brief`, etc.).
>   - Be **liberal with comments** throughout function implementations to clarify algorithmic intent, pipe handling, and memory lifecycle.
>   - Adhere to clean C11 standards and defensive programming principles.
> - **Git Commits**: The repository owner (Anders) handles committing and pushing. Always provide concise, conventional commit message suggestions when milestones, changes, or logical chunks are completed.
> - **Changelog**: Keep [CHANGELOG.md](file:///home/anders/gt/CHANGELOG.md) up-to-date with every functional change, addition, or fix under `[Unreleased]`.
> - **Versioning**: Versioning is tracked in [src/version.h](file:///home/anders/gt/src/version.h). When instructed to bump patch, minor, or major versions, update the macros in `src/version.h` and cut a new section in `CHANGELOG.md`.

---

## Core Capabilities & Feature Goals

1. **Key Management**:
   - Browse and search public and secret keys.
   - Display key details: Fingerprint, Key ID, User IDs, creation/expiry dates, trust level, subkeys, and capabilities (`[C]`, `[S]`, `[E]`, `[A]`).
   - Generate new GPG keypairs with customizable parameters.
   - Change trust levels and manage expiry.

2. **Command Preview & Educational Mode**:
   - Display the real-time equivalent command (e.g., `gpg --batch --status-fd 2 --encrypt -r <key_id> ...`).
   - Enable users to copy the command line to their system clipboard or export it as a shell script/snippet.

3. **Import & Export**:
   - Import keys from local files, clipboard, or keyservers.
   - Export public keys (armored ASCII) or secret keys safely to files or clipboard.

4. **Encryption & Decryption**:
   - Encrypt arbitrary text or files for one or multiple recipient public keys.
   - Symmetric encryption (passphrase-based) option.
   - Decrypt messages and files, showing signature verification status and signer identity.

5. **Integrated Notepad Editor**:
   - Built-in full-screen UTF-8 text editor defaulting to plain text (`.txt`) with `Ctrl+L` toggle for live Markdown (`.md`) syntax highlighting and OpenPGP armor highlighting.
   - Live horizontal column ruler and default 78-column word wrapping (`Ctrl+W` to configure column or disable).
   - Text selection with `Ctrl+A` (Select All), mouse drag, double-click word, `Ctrl+Space` anchor mark, and `Shift+Arrows` navigation.
   - Standard clipboard operations (`Ctrl+C`, `Ctrl+X`, `Ctrl+V`/`Ctrl+Y`) with OS system clipboard sync (`wl-copy`, `xclip`/`xsel`, OSC 52), Unix Emacs line killing (`Ctrl+K`), line navigation (`Home`, `Ctrl+E` / `End`), and unsaved-changes confirmation (`Are you sure? [y/n]`).
   - Direct Message encryption (supporting encrypting/replacing only the marked section), mixed plaintext/ciphertext decryption (preserving unencrypted text outside PGP blocks), and signing directly on the editor buffer.

---

## Architecture & Technology Stack

- **Language**: C (C11 standard).
- **TUI Framework**: `ncursesw` (wide-character / UTF-8 enabled).
  - Must call `setlocale(LC_ALL, "")` at startup to ensure wide characters display properly.
- **Color Scheme**: Signature **UEI-tema** 256-color palette by default (Deep Navy, Sun-Yellow, Forest Green, Amber) with 8-color fallback and 8 live-switchable themes (`Settings -> Color Preferences`).
- **Backend Architecture**: Modular Subprocess & Parser Engine (`pipe()`, `fork()`, `execvp()`).
- **Internationalisation & Localisation (i18n / l10n)**:
  - Standard GNU gettext architecture via `src/i18n.h`.
  - All user-facing strings marked with `_("...")` macro and static strings with `N_("...")`.
  - Translation source catalogs managed under `po/` (`po/POTFILES.in`, `.po` and `.mo` files).
  - Runtime locale binding via `i18n_init()` calling `setlocale(LC_ALL, "")`, `bindtextdomain()`, and `textdomain()`.
  - Build system supports `--localedir=DIR` (defaults to `${prefix}/share/locale`).
- **Build System**: GNU `./configure` + `Makefile.in` -> `Makefile` with standard targets.

---

## Keyboard Navigation Reference

| Function | Primary F-Key | Byobu/Multiplexer Alternative | Description |
| :--- | :--- | :--- | :--- |
| **Menu Bar** | `F9` | `Ctrl+T` | Toggle / activate top menu bar |
| **Quit** | `F10` or `F12` | `Ctrl+Q` or `Alt+X` | Exit application cleanly |
| **Fullscreen** | `F11` | *(Reserved)* | **Ignored** by `gt` (reserved for window managers) |
| **Help** | `F1` | `Ctrl+G` | View shortcuts and command reference |
| **Direct Menus**| - | `Alt+<Letter>` | Direct dropdown (`Alt+F`, `Alt+M`, `Alt+K`, `Alt+S`, `Alt+H`) |

---

## Directory Structure

```text
gt/
├── bin/          # Compiled executable binaries (git-ignored except .gitkeep)
├── dist/         # Packaging scripts, tarball specs, release bundles
├── lib/          # Bundled third-party libraries or vendored dependencies
├── po/           # Localization & translation catalogs (.po, .pot, POTFILES.in)
├── src/          # C source files (.c) and headers (.h)
│   ├── version.h # Project version and build metadata
│   ├── i18n.h    # Internationalization macros and domain bindings
│   ├── ui/       # TUI layout, colors, menu, and widgets
│   ├── ...       # Modular engine, parser, models, and crypto operations
├── configure     # Portable POSIX GNU configure script
├── Makefile.in   # Template for Makefile generation
├── Makefile      # Generated or standalone build targets
├── gt.1          # nroff/groff man(7) manual page (installed to mandir/man1)
├── .gitignore    # Build artifact and temporary file exclusions
├── CHANGELOG.md  # Keep a Changelog format tracking project history
├── PROJECT.md    # This file: specifications, developer notes, and roadmap
└── README.md     # User-facing summary and build guide
```

---

## Implementation Roadmap

- [x] **Milestone 0: Project Inception & Structure**
  - Define architecture and directory layout (`bin/`, `src/`, `lib/`, `dist/`).
  - Create `src/version.h`, `PROJECT.md`, `README.md`, `CHANGELOG.md`, and `.gitignore`.
  - Document Doxygen commenting and educational CLI design principles.
- [x] **Milestone 1: Build System & Core TUI Shell**
  - Implement GNU `./configure` and `Makefile.in` (compatible back to 2020 Linux distros).
  - Setup main application loop in `src/main.c`.
  - Initialize `ncursesw` with Borland color scheme, UTF-8 locale, and window resizing handling (`KEY_RESIZE`).
  - Top menu bar with application name, version, and unique first-letter menus (`File`, `Edit`, `Keys`, `Crypto`, `Settings`, `Help`).
  - Hotkey handling for `F9`, `F10`, `F12`, and Ctrl alternatives (`Ctrl+T`, `Ctrl+Q`, `Ctrl+G`), reserving `F11`.
  - Bottom status line displaying last operation result and layout scaling (80x24 baseline).
- [x] **Milestone 2: Modular GPG Subprocess & Parser Engine**
  - Subprocess runner (`pipe`/`fork`/`execvp` with `--status-fd` and non-blocking I/O).
  - Canonical command line string builder for execution and educational preview.
  - Parser for `--with-colons` machine-readable output (`pub`, `sec`, `uid`, `sub`, `fpr`).
  - Strongly-typed key models (`gt_key_t`, `gt_uid_t`, `gt_subkey_t`, `gt_keyring_t`).
- [x] **Milestone 3: Key Management System & File Dialog**
  - Implemented all core key management & batch update operations:
    1. Keypair creation (`gt_ops_create_key`)
    2. Key import (`gt_ops_import_key`)
    3. Single and batch trust level assignment (`gt_ops_set_trust`, `gt_ops_set_trust_batch`)
    4. Single and batch key export (`gt_ops_export_key`, `gt_ops_export_keys`)
    5. Key signing with local secret keys (`gt_ops_sign_key`)
    6. Single and batch key deletion (`gt_ops_delete_key`, `gt_ops_delete_keys`)
    7. Revocation certificate generation (`gt_ops_revoke_key`)
    8. Key information updates (`gt_ops_add_uid`, `gt_ops_revoke_uid`, `gt_ops_set_expire`, `gt_ops_add_subkey`)
  - Interactive Keyring Table View (`gt_key_view_render`) with `Up`/`Down`/`PgUp`/`PgDn` navigation, `Ins`/`Space`/`+`/`-`/`*` multi-selection (`[*]`), subkey inspector, and `[U]pdate` / `[E]xport` / `[D]elete` batch actions.
  - Borland Turbo Vision modal File Dialog (`gt_file_dialog_show`) with directory browsing, fnmatch globbing, and filename entry.
  - Comprehensive unit and integration test suite (`tests/test_main.c` / `make check`) running against isolated `GNUPGHOME`.
- [x] **Milestone 4: Embedded Notepad Editor & Crypto Operations**
  - Rudimentary full-screen UTF-8 Markdown-aware editor (`src/ui/editor.c`) with live Markdown & OpenPGP armor syntax highlighting, line numbers, clipboard Cut/Copy/Paste, File Open/Save, and mouse positioning.
  - Complete `Message` menu workflows (`src/ui/crypto_view.c` & `src/gpg/gpg_ops.c`): multi-recipient & symmetric Encrypt (`Ctrl+R`), Decrypt (`Ctrl+D`), Clearsign & Detached Sign (`Ctrl+B`), and inline/detached Verify (`Ctrl+Y`) with live `GPG $` CLI display, plus standalone `File` menu crypto operations with ASCII Armor/Binary and Inline/Detached signing checkboxes.
- [ ] **Milestone 5: Packaging & Distribution**
  - Packaging scripts in `dist/` (e.g. source tarball creation, `.deb`/`.rpm`/`PKGBUILD` specs, release polish).

---

## Proposed Improvements & Future Backlog

The following prioritized improvements were identified from a full audit of the codebase:

### 1. Security & Cryptographic Hardening (High Priority)
- **Passphrases via `--passphrase-fd` instead of `argv`**: Update `src/gpg/gpg_cmd.c` and `src/gpg/gpg_runner.c` to deliver passphrases over a dedicated pipe (`--passphrase-fd 4`) rather than `--passphrase <value>` so secrets never appear in `/proc/<pid>/cmdline` or `ps` output.
- **Compiler-safe memory wiping**: Replace plain `memset()` on sensitive passphrase/plaintext buffers (`src/ui/crypto_view.c`, `src/ui/key_view.c`, `src/gpg/gpg_ops.c`) with `explicit_bzero()` (or a portable `volatile` wipe helper) so `-O2` dead-store elimination cannot strip zeroing.
- **Core-dump protection**: Call `prctl(PR_SET_DUMPABLE, 0)` on Linux at startup so decrypted messages and passphrases cannot leak into core dump files on crash.
- **Key generation passphrase wiring**: In `gt_cmd_build_gen_key()` (`src/gpg/gpg_cmd.c`), emit `Passphrase:` in the batch parameter block when a non-empty passphrase is supplied (rather than only omitting `%no-protection`).

### 2. Core Feature Completion (High Priority)
- **Settings Dialogs & Persistent Configuration (`Alt+S`)**: Implement modal dialogs for `GPG Executable Path`, `Keyserver Config`, and `Display Options` (currently status stubs in `src/main.c`) and persist all settings—including selected color theme—in `$XDG_CONFIG_HOME/gt/gt.conf` (`~/.config/gt/gt.conf`).
- **Configurable `gpg` Binary Path**: Replace hardcoded `"gpg"` in `src/gpg/gpg_cmd.c` with a central `gt_gpg_get_binary()` setting backed by `Settings -> GPG Executable Path` and optional `$GT_GPG_BIN` override.
- **Interactive Key Search & Keyserver Support (`Keys -> Search Keys...`)**: Currently `MENU_ACTION_KEYS_SEARCH` only opens the public keyring view. Add an in-view `/` live filter bar (matching Name, Email, Key ID, or Fingerprint) plus keyserver search/receive/send (`--search-keys`, `--recv-keys`, `--send-keys`).
- **Command History Log & Script Export (`File -> Command Log`)**: Expand the single-command preview into a scrollable history ring buffer (e.g., last 50 executed `gpg` commands) with copy-to-clipboard and "Export as `.sh` script" support to strengthen the educational mission.

### 3. Editor & UX Enhancements (Medium Priority)
- **Undo / Redo in Markdown Editor**: Add a lightweight edit history stack (`Ctrl+Z` / `Alt+U`) in `src/ui/editor.c` to safely revert accidental cuts, line kills, or edits.
- **In-Editor Search (`Ctrl+F`) & Status Metrics**: Add incremental find in the editor and display selection byte/character count in the editor header bar.
- **Keyring Health & Expiration Badges**: Highlight expired (`[EXP]`), revoked (`[REV]`), or soon-expiring (< 30 days) keys with distinct warning/error colors in `src/ui/key_view.c`.
- **Secret Key Backup Export**: Support exporting secret keys (`--export-secret-keys`) from the Secret Keys view with an explicit security confirmation dialog.

### 4. Reliability, i18n & Developer Tooling (Medium Priority)
- **Subprocess Timeout & Cancellation**: Add a configurable timeout and `Esc` interrupt handling inside `gpg_runner.c`'s `poll()` loop so a stalled `gpg-agent` or unreachable keyserver cannot hang the TUI.
- **Complete GNU `gettext` Localization (`po/`)**: Wrap remaining UI strings in `_("...")`, add `make update-po` / `xgettext` targets to `Makefile.in`, generate `po/gt.pot`, and add initial translations (e.g., `po/sv.po` for Swedish).
- **Sanitizer & Static Analysis Targets**: Add `make check-asan` (`-fsanitize=address,undefined`) and optional `cppcheck` / `clang-tidy` targets to `Makefile.in` for continuous memory-safety verification.
- **Linux Distribution Packaging (`dist/`)**: Add RPM (`dist/gt.spec`), Debian (`dist/debian/`), and Arch (`dist/PKGBUILD`) packaging definitions alongside `make dist`.

---

## Current Status

- **Version**: `0.1.0 (unrel)`
- **Key Management**: Complete (Creation, Import, Batch Trust, Batch Export, Sign, Batch Delete, Update Key Info, Revoke).
- **Markdown Editor & Crypto**: Complete (Full-screen `.txt`/`.md` editor with column ruler, 78-col wrap (`Ctrl+W`), `Ctrl+L` mode toggle, `Ctrl+A` Select All, OS clipboard sync, unsaved-changes guard, marked-section Encrypt (`Ctrl+R`), mixed plaintext/ciphertext Decrypt (`Ctrl+D`), Sign/Verify, and File Encrypt/Decrypt/Sign/Verify with Format & Signing checkboxes).
- **File Dialog & UI**: Complete (UEI-tema default + 8 themes, UTF-8 display-column alignment, aligned dialog labels on ':', recessed fields, checkboxes, mouse clicks).
- **Test Suite**: 202 / 202 unit & isolated-`GNUPGHOME` integration tests passing (100%).
- **Next Logical Step**: Security hardening (`--passphrase-fd`, safe zeroing), Settings dialogs + config persistence, and Milestone 5 packaging polish.
