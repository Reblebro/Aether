CC ?= cc
CFLAGS ?= -O2 -g0
WARN = -std=c11 -Wall -Wextra -Werror
GTK = $(shell pkg-config --cflags --libs gtk+-3.0)
all: seth-browser
seth-browser: browser.c core.c core.h astral.h
	$(CC) $(CFLAGS) $(WARN) browser.c core.c -o $@ $(GTK) -ldl
core-test: core.c test_core.c core.h
	$(CC) $(CFLAGS) $(WARN) core.c test_core.c -o core-test
	./core-test
clean:
	rm -f seth-browser core-test
.PHONY: all core-test clean
