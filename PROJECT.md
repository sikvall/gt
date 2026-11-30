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

The following remaining improvements are queued for future milestones:

### 1. Core Feature Completion
- **Interactive Key Search & Keyserver Support (`Keys -> Search Keys...`)**: Currently `MENU_ACTION_KEYS_SEARCH` only opens the public keyring view. Add an in-view `/` live filter bar (matching Name, Email, Key ID, or Fingerprint) plus keyserver search/receive/send (`--search-keys`, `--recv-keys`, `--send-keys`).
- **Command History Script Export**: Allow exporting entries from the GPG Command History Log as a runnable `.sh` script.

### 2. Editor & UX Enhancements
- **In-Editor Search (`Ctrl+F`) & Status Metrics**: Add incremental find in the editor and display selection byte/character count in the editor header bar.

### 3. Kleopatra-Inspired GPG Capabilities (Backlog)
High-value GnuPG features found in Kleopatra that fit naturally into a fast terminal TUI and reinforce `gt`'s educational CLI goal:
- **WKD (Web Key Directory) & Keyring Refresh**:
  - Look up and fetch public keys directly by email address via WKD (`gpg --locate-external-keys --auto-key-locate clear,wkd,nodefault <email>`).
  - Publish public keys to a keyserver (`--send-keys`), fetch by Key ID/fingerprint (`--recv-keys`), and **Refresh Keyring** (`--refresh-keys`) to pull updated expirations and revocations.
- **Smartcard & Hardware Token Management (YubiKey / Nitrokey)**:
  - Inspect connected OpenPGP smartcards (`gpg --card-status`): card serial, cardholder, PIN retry counters, and Sign/Encrypt/Auth key slots.
  - Fetch public key from card URL (`fetch`), change PIN/Admin PIN, and transfer subkeys to card (`keytocard`).
- **Certifications & Web-of-Trust Inspector**:
  - List all signatures/certifications on a key (`gpg --list-sigs --with-colons`), distinguishing exportable vs. local-only (`lsign`) and revoked signatures.
  - Support choosing **Exportable** vs. **Local-only** certification (`--quick-sign-key` vs. `--quick-lsign-key`) and optional certification expiration when signing keys.
  - Import and apply an existing revocation certificate (`gpg --import <revoke.asc>`) with an explicit irreversible-action warning modal.
- **Passphrase Management & `gpg-agent` Cache Control**:
  - **Change Passphrase** on an existing secret key (`gpg --passwd <fpr>`).
  - **Clear Cached Passphrases / Lock Agent** (`gpgconf --reload gpg-agent`) via a single menu action/hotkey when stepping away from the terminal.
- **Folder / Archive Encryption & Decryption (`.tar.gpg` / `.tar.asc`)**:
  - Encrypt/sign an entire directory into a single `.tar.gpg` or `.tar.asc` archive (`tar cf - <dir> | gpg --encrypt ...`), and decrypt + extract archives cleanly.
- **Checksum File Generation & Verification (`SHA256SUMS` / `SHA512SUMS`)**:
  - Generate and verify `SHA256SUMS` / `SHA512SUMS` manifests (optionally clearsigned as `SHA256SUMS.asc`) for multi-file integrity workflows.
- **Import Key from Clipboard & Quick Clipboard Crypto**:
  - Import an ASCII-armored public/secret key directly from the editor/clipboard (`-----BEGIN PGP PUBLIC KEY BLOCK-----`) without saving it to a temporary file first.
  - Quick *Decrypt/Verify Clipboard* action for fast copy-paste workflows with email clients and browsers.
- **Keyring Filter Tabs & Sorting**:
  - Quick filter views in Key Manager analogous to Kleopatra's tabs (*My Keys*, *Trusted*, *Other*, *Expired/Revoked*) plus column sorting (Name, Email, Created, Expires, Trust).
- **Offline Verification & Paper Backup Aids**:
  - Display 4-character grouped fingerprints for easy verbal/key-signing-party verification and optional ASCII QR-code / paperkey-style export for offline backups.
- **GnuPG Diagnostics & Environment View (`gpgconf`)**:
  - Built-in diagnostics modal showing `gpg --version`, active `GNUPGHOME`, `gpg-agent` / `pinentry` status, supported ciphers/digests, and `~/.gnupg` permission checks (`0700`).

### 4. Reliability, i18n & Developer Tooling
- **Subprocess Timeout & Cancellation**: Add a configurable timeout and `Esc` interrupt handling inside `gpg_runner.c`'s `poll()` loop so a stalled `gpg-agent` or unreachable keyserver cannot hang the TUI.
- **Complete GNU `gettext` Localization (`po/`)**: Wrap remaining UI strings in `_("...")`, add `make update-po` / `xgettext` targets to `Makefile.in`, generate `po/gt.pot`, and add initial translations (e.g., `po/sv.po` for Swedish).
- **Sanitizer & Static Analysis Targets**: Add `make check-asan` (`-fsanitize=address,undefined`) and optional `cppcheck` / `clang-tidy` targets to `Makefile.in` for continuous memory-safety verification.
- **Linux Distribution Packaging (`dist/`)**: Add RPM (`dist/gt.spec`), Debian (`dist/debian/`), and Arch (`dist/PKGBUILD`) packaging definitions alongside `make dist`.

---

## Current Status

- **Version**: `0.1.0 (unrel)`
- **Key Management**: Complete (Creation, Import, Binary/Armored Public & Secret Key Backup Export, Revocation Cert Export, Keyring Health Badges `[OK]`/`[<30d]`/`[EXP]`/`[REV]`, Batch Trust, Sign, Batch Delete, Update Key Info).
- **Markdown Editor & Crypto**: Complete (Full-screen `.txt`/`.md` editor with column ruler, 78-col wrap (`Ctrl+W`), `Ctrl+L` mode toggle, `Ctrl+A` Select All, Undo/Redo (`Ctrl+Z`/`Ctrl+^`), OS clipboard sync, unsaved-changes guard, marked-section Encrypt (`Ctrl+R`), mixed plaintext/ciphertext Decrypt (`Ctrl+D`), Sign/Verify, and File Encrypt/Decrypt/Sign/Verify with Format & Signing checkboxes).
- **Settings, Security & History**: Complete (Persistent `~/.config/gt/settings` key=value store with configurable `gpg` path, `--passphrase-fd 4` pipe delivery, `gt_secure_zero()`, `prctl(PR_SET_DUMPABLE, 0)`, and 50-entry scrollable GPG Command History Log).
- **Test Suite**: 218 / 218 unit & isolated-`GNUPGHOME` integration tests passing (100%).
- **Next Logical Step**: Milestone 5 — Keyserver search/sync, GNU `gettext` translations, and Linux distribution packaging.
