CC ?= cc
CFLAGS ?= -O2 -g0
WARN = -std=c11 -Wall -Wextra -Werror
GTK = $(shell pkg-config --cflags --libs gtk+-3.0)
all: aether
update_helpers.h: helper_migration.py tools/embed-update-helpers.py update_aether.py preview_channel.py managed_activation.py VERSION
	python3 tools/embed-update-helpers.py

aether: browser.c core.c core.h update_ui.h update_helpers.h astral.h celestial.h theme_policy.h render_policy.h checkpoint_worker.h fleet_dispatch.h fleet_status.h fleet_load_gate.h fleet_reload.h interactive_resize.h
	$(CC) $(CFLAGS) $(WARN) browser.c core.c -o $@ $(GTK) -ldl
core-test: core.c test_core.c core.h theme_policy.h
	$(CC) $(CFLAGS) $(WARN) core.c test_core.c -o core-test
	./core-test
render-test: test_render_policy.c render_policy.h
	$(CC) $(CFLAGS) $(WARN) test_render_policy.c -o render-test
	./render-test
checkpoint-test: test_checkpoint_worker.c checkpoint_worker.h core.c core.h
	$(CC) $(CFLAGS) $(WARN) test_checkpoint_worker.c core.c -o checkpoint-test $(shell pkg-config --cflags --libs gthread-2.0)
	./checkpoint-test
fleet-test: test_fleet_dispatch.c fleet_dispatch.h
	$(CC) $(CFLAGS) $(WARN) test_fleet_dispatch.c -o fleet-test
	./fleet-test
clean:
	rm -f aether core-test render-test checkpoint-test fleet-test
.PHONY: all core-test render-test checkpoint-test fleet-test clean
