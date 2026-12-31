PREFIX      ?= /usr
BINDIR      ?= $(PREFIX)/bin
MANDIR      ?= $(PREFIX)/share/man/man1
UNITDIR     ?= $(PREFIX)/lib/systemd/system
BASHCOMPDIR ?= $(PREFIX)/share/bash-completion/completions
ZSHCOMPDIR  ?= $(PREFIX)/share/zsh/site-functions
FISHCOMPDIR ?= $(PREFIX)/share/fish/vendor_completions.d

CC             ?= cc
STRIP          ?= strip
CHECKPATCH     ?= /usr/src/linux/scripts/checkpatch.pl
CODESPELL_DICT ?= $(firstword $(wildcard \
	/usr/lib/python3.*/site-packages/codespell_lib/data/dictionary.txt \
	/usr/lib/python3/dist-packages/codespell_lib/data/dictionary.txt \
	/usr/share/codespell/dictionary.txt))

CFLAGS  ?= -Os -flto -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
LDFLAGS ?= -flto -Wl,--gc-sections -Wl,--as-needed
LDLIBS   = -lsqlite3

override CFLAGS += -std=c23 -Wall -Wextra -pedantic

BUILD_INFO ?=
ifneq ($(BUILD_INFO),)
override CFLAGS += -DCUPTIME_BUILD_INFO=\"$(BUILD_INFO)\"
endif

CHECKPATCH_FLAGS = --no-tree -f $(if $(CODESPELL_DICT),--codespell --codespellfile $(CODESPELL_DICT))
# CHECKPATCH_IGNORE_C = SPLIT_STRING
# CHECKPATCH_IGNORE_H = FILE_PATH_CHANGES

TARGET   = cuptime
SRCS     = main.c db.c display.c
HDRS     = cuptime.h
OBJS     = $(SRCS:.c=.o)

.PHONY: all strip install uninstall clean check

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

strip: $(TARGET)
	$(STRIP) --strip-all --remove-section=.comment --remove-section=.note $(TARGET)

%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c -o $@ $<

check:
	@if [ ! -x "$(CHECKPATCH)" ]; then \
		echo "checkpatch.pl not found at $(CHECKPATCH)"; \
		exit 1; \
	fi
	$(CHECKPATCH) $(CHECKPATCH_FLAGS) $(if $(CHECKPATCH_IGNORE_C),--ignore $(CHECKPATCH_IGNORE_C)) $(SRCS)
	$(CHECKPATCH) $(CHECKPATCH_FLAGS) $(if $(CHECKPATCH_IGNORE_H),--ignore $(CHECKPATCH_IGNORE_H)) $(HDRS)

install: all
	install -Dm755 $(TARGET) "$(DESTDIR)$(BINDIR)/$(TARGET)"
	install -Dm644 cuptime.1 "$(DESTDIR)$(MANDIR)/cuptime.1"
	install -Dm644 systemd/cuptime.service "$(DESTDIR)$(UNITDIR)/cuptime.service"
	sed -i "s|/usr/bin/cuptime|$(BINDIR)/cuptime|g" "$(DESTDIR)$(UNITDIR)/cuptime.service"
	install -Dm644 systemd/cuptime-sync.service "$(DESTDIR)$(UNITDIR)/cuptime-sync.service"
	sed -i "s|/usr/bin/cuptime|$(BINDIR)/cuptime|g" "$(DESTDIR)$(UNITDIR)/cuptime-sync.service"
	install -Dm644 systemd/cuptime.timer "$(DESTDIR)$(UNITDIR)/cuptime.timer"
	install -Dm644 completions/cuptime.bash "$(DESTDIR)$(BASHCOMPDIR)/cuptime"
	install -Dm644 completions/_cuptime "$(DESTDIR)$(ZSHCOMPDIR)/_cuptime"
	install -Dm644 completions/cuptime.fish "$(DESTDIR)$(FISHCOMPDIR)/cuptime.fish"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/$(TARGET)"
	rm -f "$(DESTDIR)$(MANDIR)/cuptime.1"
	rm -f "$(DESTDIR)$(UNITDIR)/cuptime.service"
	rm -f "$(DESTDIR)$(UNITDIR)/cuptime-sync.service"
	rm -f "$(DESTDIR)$(UNITDIR)/cuptime.timer"
	rm -f "$(DESTDIR)$(BASHCOMPDIR)/cuptime"
	rm -f "$(DESTDIR)$(ZSHCOMPDIR)/_cuptime"
	rm -f "$(DESTDIR)$(FISHCOMPDIR)/cuptime.fish"

clean:
	rm -f $(TARGET) $(OBJS)
