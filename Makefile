PREFIX ?= $(HOME)/.local
CFLAGS ?= -O2 -Wall -Wextra
PKGS = gtk+-3.0 x11 xfixes

shake-to-locate: shake-to-locate.c
	$(CC) $(CFLAGS) $(shell pkg-config --cflags $(PKGS)) -o $@ $< $(shell pkg-config --libs $(PKGS)) -lm

test: shake-to-locate
	./shake-to-locate --test

install: shake-to-locate
	install -Dm755 shake-to-locate $(PREFIX)/bin/shake-to-locate
	mkdir -p $(HOME)/.config/autostart
	sed "s|^Exec=.*|Exec=$(PREFIX)/bin/shake-to-locate|" shake-to-locate.desktop > $(HOME)/.config/autostart/shake-to-locate.desktop

clean:
	rm -f shake-to-locate

.PHONY: test install clean
