CC ?= cc
CFLAGS ?= -O2 -g0
WARN = -std=c11 -Wall -Wextra -Werror
GTK = $(shell pkg-config --cflags --libs gtk+-3.0 sqlite3)
all: aether
update_helpers.h: helper_migration.py tools/embed-update-helpers.py update_aether.py preview_channel.py managed_activation.py VERSION
	python3 tools/embed-update-helpers.py

aether: browser.c auth_policy.h dispatch_store.c dispatch_store.h dispatch_panel.h dispatch_delivery.h dispatch_delivery_gtk.h dispatch_router.h dispatch_router_gtk.h core.c core.h update_ui.h update_helpers.h astral.h celestial.h theme_policy.h render_policy.h
	$(CC) $(CFLAGS) $(WARN) browser.c core.c dispatch_store.c -o $@ $(GTK) -ldl
core-test: core.c test_core.c core.h theme_policy.h
	$(CC) $(CFLAGS) $(WARN) core.c test_core.c -o core-test
	./core-test
auth-test: core.c test_auth_policy.c core.h auth_policy.h
	$(CC) $(CFLAGS) $(WARN) core.c test_auth_policy.c -o auth-test
	./auth-test
render-test: test_render_policy.c render_policy.h
	$(CC) $(CFLAGS) $(WARN) test_render_policy.c -o render-test
	./render-test
dispatch-test: dispatch_store.c dispatch_store.h test_dispatch_store.c
	$(CC) $(CFLAGS) $(WARN) dispatch_store.c test_dispatch_store.c -o dispatch-test $(shell pkg-config --cflags --libs glib-2.0 sqlite3)
	./dispatch-test
clean:
	rm -f aether core-test auth-test render-test dispatch-test
.PHONY: all core-test auth-test render-test dispatch-test clean
