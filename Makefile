PREFIX ?= /usr/local
BINDIR := $(PREFIX)/bin

CXX ?= g++
CXXFLAGS += -O2 -std=c++17 -Wall
PKGS := gtk+-3.0 ayatana-appindicator3-0.1
CXXFLAGS += $(shell pkg-config --cflags $(PKGS))
LDLIBS += $(shell pkg-config --libs $(PKGS))

BIN := ddc-brightness-tray
SRC := src/main.cpp

all: $(BIN)

$(BIN): $(SRC)
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDLIBS)

install: $(BIN)
	install -Dm755 $(BIN) $(DESTDIR)$(BINDIR)/$(BIN)
	install -Dm644 ddc-brightness-tray.desktop $(DESTDIR)$(PREFIX)/share/applications/ddc-brightness-tray.desktop

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(BIN) $(DESTDIR)$(PREFIX)/share/applications/ddc-brightness-tray.desktop

clean:
	rm -f $(BIN)

.PHONY: install uninstall clean
