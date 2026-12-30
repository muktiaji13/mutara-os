CC ?= gcc
MUTARA_BUILD_TMP ?= /tmp
BUILD_DIR ?= $(MUTARA_BUILD_TMP)/mutara-osd-build
QA_DIR ?= $(MUTARA_BUILD_TMP)/qa-screenshots

EXTRA_CFLAGS ?=
CFLAGS_BASE := -std=c11 -O2 -Wall -Wextra -Werror $(EXTRA_CFLAGS)
PKG_MODULES := gtk+-3.0 gdk-x11-3.0 gio-unix-2.0 x11 xi xcomposite xrender cairo
GTK_CFLAGS := $(shell pkg-config --cflags $(PKG_MODULES))
GTK_LIBS := $(shell pkg-config --libs $(PKG_MODULES)) -lm -ldl

OSD_SRCS := src/main.c src/osd_core.c src/config_ui.c src/gesture.c src/x11_windows.c src/workspace_overview.c src/switcher.c src/wifi_core.c src/wifi_popup.c src/launchpad_core.c src/launchpad.c src/dock_core.c src/dock.c
OSD_HDRS := src/osd_core.h src/config_ui.h src/gesture.h src/libinput_dl.h src/x11_windows.h src/workspace_overview.h src/switcher.h src/wifi_core.h src/wifi_popup.h src/launchpad_core.h src/launchpad.h src/dock_core.h src/dock.h

.PHONY: all release test preview-screenshots clean

all: release

release: $(BUILD_DIR)/mutara-osd

$(BUILD_DIR)/mutara-osd: $(OSD_SRCS) $(OSD_HDRS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) $(GTK_CFLAGS) -o $@ $(OSD_SRCS) $(GTK_LIBS)

test: $(BUILD_DIR)/test_osd_core $(BUILD_DIR)/test_x11_cache $(BUILD_DIR)/test_wifi_core $(BUILD_DIR)/test_launchpad_core $(BUILD_DIR)/test_dock_core
	$(BUILD_DIR)/test_osd_core
	$(BUILD_DIR)/test_x11_cache
	$(BUILD_DIR)/test_wifi_core
	$(BUILD_DIR)/test_launchpad_core
	$(BUILD_DIR)/test_dock_core

$(BUILD_DIR)/test_osd_core: tests/test_osd_core.c src/osd_core.c src/osd_core.h src/config_ui.c src/config_ui.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) -o $@ tests/test_osd_core.c src/osd_core.c src/config_ui.c -lm

$(BUILD_DIR)/test_x11_cache: tests/test_x11_cache.c src/x11_windows.c src/x11_windows.h src/osd_core.c src/config_ui.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) $(GTK_CFLAGS) -o $@ tests/test_x11_cache.c src/x11_windows.c src/osd_core.c src/config_ui.c $(GTK_LIBS)

$(BUILD_DIR)/test_wifi_core: tests/test_wifi_core.c src/wifi_core.c src/wifi_core.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) -o $@ tests/test_wifi_core.c src/wifi_core.c

$(BUILD_DIR)/test_launchpad_core: tests/test_launchpad_core.c src/launchpad_core.c src/launchpad_core.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) -o $@ tests/test_launchpad_core.c src/launchpad_core.c

$(BUILD_DIR)/test_dock_core: tests/test_dock_core.c src/dock_core.c src/dock_core.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) -o $@ tests/test_dock_core.c src/dock_core.c

preview-screenshots: $(BUILD_DIR)/mutara-osd
	@mkdir -p $(QA_DIR)
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-osd-brightness 65 $(QA_DIR)/osd-brightness.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-osd-volume 72 0 $(QA_DIR)/osd-volume.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-osd-volume 0 1 $(QA_DIR)/osd-mute.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-popup-slider 45 $(QA_DIR)/osd-popup-and-pill.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-workspace-overview glass $(QA_DIR)/overview-glass.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-switcher-compact glass $(QA_DIR)/switcher-compact-glass.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-switcher-live glass $(QA_DIR)/switcher-live-glass.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-launchpad glass $(QA_DIR)/launchpad-glass.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-osd --preview-dock glass $(QA_DIR)/dock-glass.png

clean:
	rm -rf $(BUILD_DIR)
