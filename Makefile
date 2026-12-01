CC ?= cc
CFLAGS ?= -O2 -g0
WARN = -std=c11 -Wall -Wextra -Werror
GTK = $(shell pkg-config --cflags --libs gtk+-3.0)
all: aether
aether: browser.c core.c core.h astral.h celestial.h theme_policy.h
	$(CC) $(CFLAGS) $(WARN) browser.c core.c -o $@ $(GTK) -ldl
core-test: core.c test_core.c core.h theme_policy.h
	$(CC) $(CFLAGS) $(WARN) core.c test_core.c -o core-test
	./core-test
clean:
	rm -f aether core-test
.PHONY: all core-test clean
