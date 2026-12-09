PREFIX  ?= /usr
BINDIR  ?= $(PREFIX)/bin
MANDIR  ?= $(PREFIX)/share/man/man1
UNITDIR ?= $(PREFIX)/lib/systemd/system

CC      ?= cc
STRIP   ?= strip
CFLAGS  ?= -Os -flto -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
LDFLAGS ?= -flto -s -Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none
# CFLAGS  ?= -O3 -flto -Wall -Wextra -pedantic -std=c17
# LDFLAGS ?= -flto -s
LDLIBS   = -lsqlite3

override CFLAGS += -std=c23 -Wall -Wextra -pedantic

TARGET   = cuptime
OBJS     = main.o db.o display.o

.PHONY: all install uninstall clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)
	$(STRIP) --strip-all --remove-section=.comment --remove-section=.note $@

%.o: %.c cuptime.h
	$(CC) $(CFLAGS) -c -o $@ $<

install: all
	install -Dm755 $(TARGET) "$(DESTDIR)$(BINDIR)/$(TARGET)"
	install -Dm644 cuptime.1 "$(DESTDIR)$(MANDIR)/cuptime.1"
	install -Dm644 systemd/cuptime.service "$(DESTDIR)$(UNITDIR)/cuptime.service"
	sed -i "s|/usr/bin/cuptime|$(BINDIR)/cuptime|g" "$(DESTDIR)$(UNITDIR)/cuptime.service"
	install -Dm644 systemd/cuptime-sync.service "$(DESTDIR)$(UNITDIR)/cuptime-sync.service"
	sed -i "s|/usr/bin/cuptime|$(BINDIR)/cuptime|g" "$(DESTDIR)$(UNITDIR)/cuptime-sync.service"
	install -Dm644 systemd/cuptime-sync.timer "$(DESTDIR)$(UNITDIR)/cuptime-sync.timer"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/$(TARGET)"
	rm -f "$(DESTDIR)$(MANDIR)/cuptime.1"
	rm -f "$(DESTDIR)$(UNITDIR)/cuptime.service"
	rm -f "$(DESTDIR)$(UNITDIR)/cuptime-sync.service"
	rm -f "$(DESTDIR)$(UNITDIR)/cuptime-sync.timer"

clean:
	rm -f $(TARGET) $(OBJS)
