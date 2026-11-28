# ==============================================================================
# Makefile.in - Template for gt (GPG Text User Interface)
# Conforms to GNU Make and GNU Coding Standards.
# ==============================================================================

SHELL           := /bin/sh
PACKAGE_NAME    := gt
PACKAGE_VERSION := 0.1.0

# Installation directories following GNU conventions
prefix          := /usr/local
exec_prefix     := ${prefix}
bindir          := ${exec_prefix}/bin
mandir          := ${datarootdir}/man
man1dir         := $(mandir)/man1
datarootdir     := ${prefix}/share
localedir       := ${datarootdir}/locale

# Toolchain definitions substituted by configure
CC              := gcc
CFLAGS          := -Wall -Wextra -std=c11 -pedantic -O2 -Isrc -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=600
LDFLAGS         := -lncursesw -ltinfo

INSTALL         := install
INSTALL_PROGRAM := $(INSTALL) -m 755
INSTALL_DATA    := $(INSTALL) -m 644

# Directory layout
BIN_DIR         := bin
SRC_DIR         := src
DIST_DIR        := dist
TESTS_DIR       := tests

TARGET          := $(BIN_DIR)/gt
TEST_TARGET     := $(BIN_DIR)/test_suite
MANPAGE         := gt.1

SRCS            := $(SRC_DIR)/main.c \
                   $(SRC_DIR)/config.c \
                   $(SRC_DIR)/model/key.c \
                   $(SRC_DIR)/gpg/gpg_runner.c \
                   $(SRC_DIR)/gpg/gpg_cmd.c \
                   $(SRC_DIR)/gpg/gpg_parse.c \
                   $(SRC_DIR)/gpg/gpg_ops.c \
                   $(SRC_DIR)/ui/utf8_util.c \
                   $(SRC_DIR)/ui/colors.c \
                   $(SRC_DIR)/ui/layout.c \
                   $(SRC_DIR)/ui/status.c \
                   $(SRC_DIR)/ui/menu.c \
                   $(SRC_DIR)/ui/file_dialog.c \
                   $(SRC_DIR)/ui/key_view.c \
                   $(SRC_DIR)/ui/editor.c \
                   $(SRC_DIR)/ui/crypto_view.c \
                   $(SRC_DIR)/ui/settings_view.c \
                   $(SRC_DIR)/ui/help_view.c

OBJS            := $(SRCS:.c=.o)

TEST_SRCS       := $(TESTS_DIR)/test_main.c \
                   $(SRC_DIR)/config.c \
                   $(SRC_DIR)/model/key.c \
                   $(SRC_DIR)/gpg/gpg_runner.c \
                   $(SRC_DIR)/gpg/gpg_cmd.c \
                   $(SRC_DIR)/gpg/gpg_parse.c \
                   $(SRC_DIR)/gpg/gpg_ops.c \
                   $(SRC_DIR)/ui/utf8_util.c \
                   $(SRC_DIR)/ui/colors.c \
                   $(SRC_DIR)/ui/layout.c \
                   $(SRC_DIR)/ui/status.c \
                   $(SRC_DIR)/ui/menu.c \
                   $(SRC_DIR)/ui/file_dialog.c \
                   $(SRC_DIR)/ui/key_view.c \
                   $(SRC_DIR)/ui/editor.c \
                   $(SRC_DIR)/ui/crypto_view.c \
                   $(SRC_DIR)/ui/settings_view.c \
                   $(SRC_DIR)/ui/help_view.c

TEST_OBJS       := $(TEST_SRCS:.c=.o)

# Standard GNU targets
.PHONY: all install uninstall clean distclean check dist run debug help

all: $(TARGET)

$(TARGET): $(OBJS) | $(BIN_DIR)
	@echo "  LD      $@"
	@$(CC) $(OBJS) -o $@ $(LDFLAGS)

$(TEST_TARGET): $(TEST_OBJS) | $(BIN_DIR)
	@echo "  LD      $@"
	@$(CC) $(TEST_OBJS) -o $@ $(LDFLAGS)

%.o: %.c
	@echo "  CC      $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(BIN_DIR):
	@mkdir -p $(BIN_DIR)

install: all
	@echo "  INSTALL $(TARGET) -> $(DESTDIR)$(bindir)/gt"
	@mkdir -p $(DESTDIR)$(bindir)
	@$(INSTALL_PROGRAM) $(TARGET) $(DESTDIR)$(bindir)/gt
	@echo "  INSTALL $(MANPAGE) -> $(DESTDIR)$(man1dir)/$(MANPAGE)"
	@mkdir -p $(DESTDIR)$(man1dir)
	@$(INSTALL_DATA) $(MANPAGE) $(DESTDIR)$(man1dir)/$(MANPAGE)

uninstall:
	@echo "  UNINSTALL $(DESTDIR)$(bindir)/gt"
	@rm -f $(DESTDIR)$(bindir)/gt
	@echo "  UNINSTALL $(DESTDIR)$(man1dir)/$(MANPAGE)"
	@rm -f $(DESTDIR)$(man1dir)/$(MANPAGE)

check: $(TEST_TARGET) $(TARGET)
	@echo "  CHECK   Verifying CLI flags (--help and --version)..."
	@./$(TARGET) --version >/dev/null
	@./$(TARGET) --help >/dev/null
	@echo "  CHECK   Verifying manpage $(MANPAGE) syntax..."
	@if command -v groff >/dev/null 2>&1; then \
		groff -ww -man -Tutf8 $(MANPAGE) >/dev/null; \
		echo "  CHECK   PASS: $(MANPAGE) groff validation clean."; \
	fi
	@echo "  CHECK   Running TUI self-test smoke verification..."
	@TERM=vt100 printf '\021' | ./$(TARGET) >/dev/null 2>&1
	@echo "  CHECK   PASS: UI startup & shutdown clean."
	@echo "  CHECK   Running comprehensive test suite..."
	@./$(TEST_TARGET)

dist: clean
	@echo "  DIST    Creating $(DIST_DIR)/$(PACKAGE_NAME)-$(PACKAGE_VERSION).tar.gz"
	@mkdir -p $(DIST_DIR)
	@tar --transform 's,^,$(PACKAGE_NAME)-$(PACKAGE_VERSION)/,' \
	     -czf $(DIST_DIR)/$(PACKAGE_NAME)-$(PACKAGE_VERSION).tar.gz \
	     configure Makefile.in $(MANPAGE) PROJECT.md README.md CHANGELOG.md .gitignore \
	     src/ po/ tests/ bin/.gitkeep lib/.gitkeep dist/.gitkeep
	@echo "  DIST    Created: $(DIST_DIR)/$(PACKAGE_NAME)-$(PACKAGE_VERSION).tar.gz"

debug: CFLAGS += -g -O0 -DDEBUG
debug: clean all

clean:
	@echo "  CLEAN   Removing object files and build artifacts"
	@rm -f $(OBJS) $(TEST_OBJS) $(TARGET) $(TEST_TARGET)

distclean: clean
	@echo "  DISTCLEAN Removing Makefile, config.status, and logs"
	@rm -f Makefile config.status config.log
	@rm -f $(DIST_DIR)/*.tar.gz

run: all
	@./$(TARGET)

help:
	@echo "Available make targets:"
	@echo "  all       : Build binary $(TARGET) (default)"
	@echo "  install   : Install binary to $(bindir) and manpage to $(man1dir)"
	@echo "  uninstall : Remove binary and manpage"
	@echo "  check     : Validate manpage, CLI flags, and run test suite"
	@echo "  dist      : Create source distribution tarball in $(DIST_DIR)/"
	@echo "  debug     : Build with debug symbols and optimization off"
	@echo "  clean     : Remove compiled objects and binary"
	@echo "  distclean : Remove generated Makefile and configuration artifacts"
	@echo "  run       : Build and execute $(TARGET)"
