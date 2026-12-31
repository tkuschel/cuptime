# SPDX-License-Identifier: MIT
PREFIX      ?= /usr
BINDIR      ?= $(PREFIX)/bin
MANDIR      ?= $(PREFIX)/share/man/man1
SYSTEMDDIR  ?= $(PREFIX)/lib/systemd/system
BASHCOMPDIR ?= $(PREFIX)/share/bash-completion/completions
ZSHCOMPDIR  ?= $(PREFIX)/share/zsh/site-functions
FISHCOMPDIR ?= $(PREFIX)/share/fish/vendor_completions.d

CC          ?= cc
STRIP       ?= strip
CHECKPATCH  ?= /usr/src/linux/scripts/checkpatch.pl
DICT_FILE   ?= $(firstword $(wildcard \
	/usr/lib/python3.*/site-packages/codespell_lib/data/dictionary.txt \
	/usr/lib/python3/dist-packages/codespell_lib/data/dictionary.txt \
	/usr/share/codespell/dictionary.txt))
SHELLCHECK  ?= $(shell command -v shellcheck 2>/dev/null)
SCRIPTS      = build-arch-local.sh release.sh tests/test_cuptime.sh

CFLAGS  ?= -Os -flto -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
LDFLAGS ?= -flto -Wl,--gc-sections -Wl,--as-needed
LDLIBS   = -lsqlite3

override CFLAGS += -std=c23 -Wall -Wextra -pedantic

BUILD_INFO ?=
ifneq ($(BUILD_INFO),)
override CFLAGS += -DCUPTIME_BUILD_INFO=\"$(BUILD_INFO)\"
endif

CHECKPATCH_FLAGS = --no-tree -f $(if $(DICT_FILE),--codespell --codespellfile $(DICT_FILE))
# CHECKPATCH_IGNORE_C = SPLIT_STRING
# CHECKPATCH_IGNORE_H = FILE_PATH_CHANGES

TARGET = cuptime
SRCS   = main.c db.c display.c
HDRS   = cuptime.h
OBJS   = $(SRCS:.c=.o)

.PHONY: all clean check test install install-strip uninstall

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c -o $@ $<

check:
	$(CHECKPATCH) $(CHECKPATCH_FLAGS) $(if $(CHECKPATCH_IGNORE_C),--ignore $(CHECKPATCH_IGNORE_C)) $(SRCS)
	$(CHECKPATCH) $(CHECKPATCH_FLAGS) $(if $(CHECKPATCH_IGNORE_H),--ignore $(CHECKPATCH_IGNORE_H)) $(HDRS)
ifneq ($(SHELLCHECK),)
	$(SHELLCHECK) $(SCRIPTS)
endif

test: $(TARGET)
	bash tests/test_cuptime.sh ./$(TARGET)

install: $(TARGET)
	install -Dm755 $(TARGET) "$(DESTDIR)$(BINDIR)/$(TARGET)"
	install -Dm644 cuptime.1 "$(DESTDIR)$(MANDIR)/cuptime.1"
	install -Dm644 systemd/cuptime.service "$(DESTDIR)$(SYSTEMDDIR)/cuptime.service"
	sed -i "s|/usr/bin/cuptime|$(BINDIR)/$(TARGET)|g" "$(DESTDIR)$(SYSTEMDDIR)/cuptime.service"
	install -Dm644 systemd/cuptime-sync.service "$(DESTDIR)$(SYSTEMDDIR)/cuptime-sync.service"
	sed -i "s|/usr/bin/cuptime|$(BINDIR)/$(TARGET)|g" "$(DESTDIR)$(SYSTEMDDIR)/cuptime-sync.service"
	install -Dm644 systemd/cuptime.timer "$(DESTDIR)$(SYSTEMDDIR)/cuptime.timer"
	install -Dm644 completions/cuptime.bash "$(DESTDIR)$(BASHCOMPDIR)/cuptime"
	install -Dm644 completions/_cuptime "$(DESTDIR)$(ZSHCOMPDIR)/_cuptime"
	install -Dm644 completions/cuptime.fish "$(DESTDIR)$(FISHCOMPDIR)/cuptime.fish"

install-strip: install
	$(STRIP) "$(DESTDIR)$(BINDIR)/$(TARGET)"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/$(TARGET)"
	rm -f "$(DESTDIR)$(MANDIR)/cuptime.1"
	rm -f "$(DESTDIR)$(SYSTEMDDIR)/cuptime.service"
	rm -f "$(DESTDIR)$(SYSTEMDDIR)/cuptime-sync.service"
	rm -f "$(DESTDIR)$(SYSTEMDDIR)/cuptime.timer"
	rm -f "$(DESTDIR)$(BASHCOMPDIR)/cuptime"
	rm -f "$(DESTDIR)$(ZSHCOMPDIR)/_cuptime"
	rm -f "$(DESTDIR)$(FISHCOMPDIR)/cuptime.fish"

clean:
	rm -f $(TARGET) $(OBJS)
