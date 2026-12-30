# SPDX-License-Identifier: GPL-3.0-or-later
# Native C11 + GTK3 + Cairo X11 Window Client for TinyDroid (--serve WebSocket protocol)

CC ?= cc
BUILD_DIR ?= $(or $(MUTARA_BUILD_TMP),/tmp)/mutara-tinydroid-view-build
PKG_GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
PKG_GTK_LIBS := $(shell pkg-config --libs gtk+-3.0)
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror

.PHONY: all release test clean

all: release

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

release: $(BUILD_DIR)
	$(CC) $(CFLAGS) $(PKG_GTK_CFLAGS) \
		-o $(BUILD_DIR)/mutara-tinydroid-view \
		src/main.c src/protocol.c src/ws_client.c \
		$(PKG_GTK_LIBS) -lcairo -lm -ldl

test: $(BUILD_DIR)
	$(CC) $(CFLAGS) $(PKG_GTK_CFLAGS) \
		-o $(BUILD_DIR)/test_protocol \
		tests/test_protocol.c src/protocol.c src/ws_client.c \
		$(PKG_GTK_LIBS) -lm
	$(BUILD_DIR)/test_protocol

clean:
	rm -rf $(BUILD_DIR)
