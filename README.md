# gt - GPG TUI

A modern, lightweight Text User Interface (TUI) for GnuPG (GPG), written in C using `ncursesw`.

## Overview

`gt` provides an intuitive terminal interface for managing GPG keys and performing everyday cryptographic operations without needing to memorize verbose command-line invocations.

In addition to easing day-to-day operations, **a core objective of `gt` is educational**: to teach users how to master GPG on the command line by providing command previews for every action.

## Key Features

- **Key Management**: List, inspect, generate, update, and manage trust levels for public and secret keys with color-coded health badges (`[OK]`, `[<30d]`, `[EXP]`, `[REV]`), ASCII-armored or binary public/secret key backup exports, and revocation certificate export.
- **Educational Command History Log**: Live `GPG $` bar plus a scrollable GPG Command History Log (`File -> Command Log` / `[P]`) recording the last 50 executed `gpg` commands.
- **Persistent Settings & Security Hardening**: Interactive Settings dialog (`Alt+S`) saved as `key=value` in `~/.config/gt/settings` (configurable `gpg` binary path, keyserver, theme, wrap column, defaults); passphrases delivered via `--passphrase-fd 4` (never exposed in `argv`), compiler-safe memory wiping (`gt_secure_zero`), and Linux core-dump protection (`PR_SET_DUMPABLE=0`).
- **Encryption, Decryption, Signing & Verification**: Multi-recipient public-key and symmetric passphrase encryption (`Ctrl+R`, encrypting only the marked selection if text is selected or the full buffer otherwise), mixed plaintext/ciphertext decryption (`Ctrl+D`, preserving all unencrypted text outside OpenPGP blocks), clearsign & detached signing (`Ctrl+B`), and inline/detached signature verification (`Ctrl+Y`). Encryption explicitly offers the choice to sign before encrypting (`Sign First` / `F3`).
- **File Menu Operations**: Standalone file encryption (with interactive checkboxes for ASCII Armor `.asc` vs Binary `.gpg`, inline signing, and detached signature creation), decryption, signing, and signature verification directly from the File menu (`Alt+F -> E/D/i/V`) without altering the active editor buffer.
- **Full-Screen UTF-8 Text & Markdown Editor**: Draft and read messages in a built-in editor (`Enter` / `Ctrl+N` / `Ctrl+O` / `Ctrl+S`) defaulting to plain text (`.txt`) with `Ctrl+L` to toggle live Markdown (`.md`) syntax highlighting; live column ruler with 78-column default word wrapping (`Ctrl+W` to configure or disable); visual text selection via `Ctrl+A` (Select All), mouse drag/double-click, `Ctrl+Space` anchor mark, and `Shift+Arrows`; OS system clipboard sync (`wl-copy`, `xclip`/`xsel`, OSC 52) on `Ctrl+C`/`Ctrl+X`/`Ctrl+K`; `Ctrl+V`/`Ctrl+Y` paste/yank; `Home` / `Ctrl+E` (End); and unsaved-changes confirmation prompts (`Are you sure? [y/n]`).
- **Full UTF-8 Support**: Wide-character display-column alignment through `ncursesw` for international character sets (`å`, `ä`, `ö`, CJK).
- **UEI-tema Color Palette**: High-contrast 256-color **UEI-tema** aesthetic by default (Navy, Sun-Yellow, Forest Green, Amber) with live switching across 8 themes (`Settings -> Color Preferences`) and full mouse click support.

## Keyboard Shortcuts

| Action | Primary Key | Byobu / Multiplexer Alternative | Notes |
| :--- | :--- | :--- | :--- |
| **Top Menu Bar** | `F9` | `Ctrl+T` | Toggle and navigate menus |
| **Quit Application** | `F10` or `F12` | `Ctrl+Q` or `Alt+X` | Clean exit |
| **Fullscreen** | `F11` | *(Reserved)* | **Ignored** by `gt` (reserved for window managers) |
| **Help Reference** | `F1` | `Ctrl+G` | View shortcuts and GPG commands |
| **Direct Menus** | - | `Alt+<Letter>` | Direct menu jump (`Alt+F`, `Alt+M`, `Alt+K`, `Alt+S`, `Alt+H`) |
| **Editor Home / End** | `Home` / `End` | `End` / `Ctrl+E` | Move cursor to beginning / end of line |
| **Editor Select All / Mark** | `Ctrl+A` / `Shift+Arrows` | `Ctrl+Space` + Move | Select entire buffer, or set anchor mark and extend range |
| **Editor Copy / Cut / Paste** | `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | Mouse Drag / Click | OS clipboard sync + visual selection |
| **Editor Kill Line & Yank** | `Ctrl+K` / `Ctrl+Y` | - | Unix standard line kill and yank (same as `Ctrl+V`) |
| **Editor Undo / Redo** | `Ctrl+Z` / `Ctrl+^` | `Ctrl+\` (Redo) | 64-step buffer undo and redo |
| **Editor Format & Wrap** | `Ctrl+L` / `Ctrl+W` | - | Toggle `.txt`/`.md` mode; configure 78-col wrap / off |
| **Message Encrypt / Decrypt** | `Ctrl+R` / `Ctrl+D` | `Alt+M` -> `E` / `D` | Encrypt selection or buffer; decrypt preserving plain text |

## Building & Installation

`gt` uses a portable GNU configuration and make build system that compiles cleanly on all major Linux distributions (Ubuntu 20.04+, Debian 10+, RHEL/CentOS 8+, Fedora, Arch, openSUSE) dating back to 2020.

### Prerequisites

- C11 compliant compiler (`gcc`, `clang`, or `cc`)
- Wide-character ncurses library (`libncursesw5-dev`, `ncurses-devel`, or equivalent)
- GnuPG (`gpg`) runtime executable

```bash
# Debian / Ubuntu:
sudo apt-get install build-essential libncursesw5-dev gnupg

# Fedora / RHEL / CentOS:
sudo dnf install gcc make ncurses-devel gnupg2

# Arch Linux:
sudo pacman -S base-devel ncurses gnupg
```

### Build Steps

```bash
# Configure the build (supports standard GNU flags like --prefix)
./configure --prefix=/usr/local

# Compile bin/gt
make

# Run verification smoke test
make check

# Preview the manual page locally
man ./gt.1

# Install binary and gt(1) manpage (optional)
sudo make install
```

## License

TBD
