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

TARGET          := $(BIN_DIR)/gt

SRCS            := $(SRC_DIR)/main.c \
                   $(SRC_DIR)/ui/colors.c \
                   $(SRC_DIR)/ui/layout.c \
                   $(SRC_DIR)/ui/status.c \
                   $(SRC_DIR)/ui/menu.c

OBJS            := $(SRCS:.c=.o)

# Standard GNU targets
.PHONY: all install uninstall clean distclean check dist run debug help

all: $(TARGET)

$(TARGET): $(OBJS) | $(BIN_DIR)
	@echo "  LD      $@"
	@$(CC) $(OBJS) -o $@ $(LDFLAGS)

%.o: %.c
	@echo "  CC      $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(BIN_DIR):
	@mkdir -p $(BIN_DIR)

install: all
	@echo "  INSTALL $(TARGET) -> $(DESTDIR)$(bindir)/gt"
	@mkdir -p $(DESTDIR)$(bindir)
	@$(INSTALL_PROGRAM) $(TARGET) $(DESTDIR)$(bindir)/gt

uninstall:
	@echo "  UNINSTALL $(DESTDIR)$(bindir)/gt"
	@rm -f $(DESTDIR)$(bindir)/gt

check: all
	@echo "  CHECK   Running self-test smoke verification..."
	@TERM=vt100 printf '\021' | ./$(TARGET) >/dev/null 2>&1
	@echo "  CHECK   PASS: $(TARGET) executed and exited cleanly."

dist: clean
	@echo "  DIST    Creating $(DIST_DIR)/$(PACKAGE_NAME)-$(PACKAGE_VERSION).tar.gz"
	@mkdir -p $(DIST_DIR)
	@tar --transform 's,^,$(PACKAGE_NAME)-$(PACKAGE_VERSION)/,' \
	     -czf $(DIST_DIR)/$(PACKAGE_NAME)-$(PACKAGE_VERSION).tar.gz \
	     configure Makefile.in PROJECT.md README.md CHANGELOG.md .gitignore \
	     src/ po/ bin/.gitkeep lib/.gitkeep dist/.gitkeep
	@echo "  DIST    Created: $(DIST_DIR)/$(PACKAGE_NAME)-$(PACKAGE_VERSION).tar.gz"

debug: CFLAGS += -g -O0 -DDEBUG
debug: clean all

clean:
	@echo "  CLEAN   Removing object files and build artifacts"
	@rm -f $(OBJS) $(TARGET)

distclean: clean
	@echo "  DISTCLEAN Removing Makefile, config.status, and logs"
	@rm -f Makefile config.status config.log
	@rm -f $(DIST_DIR)/*.tar.gz

run: all
	@./$(TARGET)

help:
	@echo "Available make targets:"
	@echo "  all       : Build binary $(TARGET) (default)"
	@echo "  install   : Install binary to $(bindir)"
	@echo "  uninstall : Remove binary from $(bindir)"
	@echo "  check     : Run smoke test verification"
	@echo "  dist      : Create source distribution tarball in $(DIST_DIR)/"
	@echo "  debug     : Build with debug symbols and optimization off"
	@echo "  clean     : Remove compiled objects and binary"
	@echo "  distclean : Remove generated Makefile and configuration artifacts"
	@echo "  run       : Build and execute $(TARGET)"
