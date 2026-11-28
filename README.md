# gt - GPG TUI

A modern, lightweight Text User Interface (TUI) for GnuPG (GPG), written in C using `ncursesw`.

## Overview

`gt` provides an intuitive terminal interface for managing GPG keys and performing everyday cryptographic operations without needing to memorize verbose command-line invocations.

In addition to easing day-to-day operations, **a core objective of `gt` is educational**: to teach users how to master GPG on the command line by providing command previews for every action.

## Key Features

- **Key Management**: List, inspect, generate, and manage trust levels for public and secret keys.
- **Educational Command Preview**: View and copy the exact `gpg` command line executed behind the scenes.
- **Easy Import & Export**: Import keys from files or keyservers and export public/private keys with a few keystrokes.
- **Encryption, Decryption, Signing & Verification**: Multi-recipient public-key and symmetric passphrase encryption (`Ctrl+R`), buffer/file decryption (`Ctrl+D`), clearsign & detached signing (`Ctrl+B`), and inline/detached signature verification (`Ctrl+Y`). Encryption explicitly offers the choice to sign before encrypting (`Sign First` / `F3`).
- **File Menu Operations**: Standalone file encryption, decryption, signing, and signature verification directly from the File menu (`Alt+F -> E/D/i/V`) without altering the active editor buffer.
- **Markdown-Aware Full-Screen Editor**: Draft and read messages in a built-in UTF-8 editor (`Enter` / `Ctrl+N` / `Ctrl+O` / `Ctrl+S`) with live syntax highlighting for Markdown headings, fenced code blocks, inline code, bold/italic, blockquotes, lists, links, and OpenPGP armor blocks; visual text selection via mouse drag/double-click, `Ctrl+Space` anchor mark, and `Shift+Arrows`; standard clipboard shortcuts (`Ctrl+C`, `Ctrl+X`, `Ctrl+V`), Unix Emacs line killing (`Ctrl+K`) and yank (`Ctrl+Y`), and line navigation (`Ctrl+A` / Home, `Ctrl+E` / End).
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
| **Editor Home / End** | `Home` / `End` | `Ctrl+A` / `Ctrl+E` | Move cursor to beginning / end of line |
| **Editor Mark & Select** | `Shift+Arrows` | `Ctrl+Space` + Move | Set anchor mark and extend selection range |
| **Editor Copy / Cut / Paste** | `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | Mouse Drag / Click | Standard clipboard and visual selection |
| **Editor Kill Line & Yank** | `Ctrl+K` / `Ctrl+Y` | - | Unix standard line kill and yank |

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
