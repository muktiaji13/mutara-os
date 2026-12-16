CC ?= gcc
BUILD_DIR ?= /mnt/hdd/home/mukti/.cache/mutara-build/tmp/mutara-greeter-build
QA_DIR ?= /mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots

CFLAGS_BASE := -std=c11 -O2 -Wall -Wextra -Werror
GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
GTK_LIBS := $(shell pkg-config --libs gtk+-3.0)

HAS_LIGHTDM := $(shell pkg-config --exists liblightdm-gobject-1 && echo 1 || echo 0)
ifeq ($(HAS_LIGHTDM),1)
  LDM_CFLAGS := $(shell pkg-config --cflags liblightdm-gobject-1)
  LDM_LIBS := $(shell pkg-config --libs liblightdm-gobject-1)
else
  LDM_CFLAGS := -DMUTARA_PREVIEW_ONLY=1
  LDM_LIBS :=
endif

.PHONY: all release preview test preview-screenshots clean

all: release

release: $(BUILD_DIR)/mutara-greeter

$(BUILD_DIR)/mutara-greeter: src/main.c src/auth_state.c src/auth_state.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) $(GTK_CFLAGS) $(LDM_CFLAGS) -o $@ src/main.c src/auth_state.c $(GTK_LIBS) $(LDM_LIBS)

$(BUILD_DIR)/mutara-greeter-preview: src/main.c src/auth_state.c src/auth_state.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) $(GTK_CFLAGS) -DMUTARA_PREVIEW_ONLY=1 -o $@ src/main.c src/auth_state.c $(GTK_LIBS)

test: $(BUILD_DIR)/test_auth_state
	$(BUILD_DIR)/test_auth_state

$(BUILD_DIR)/test_auth_state: tests/test_auth_state.c src/auth_state.c src/auth_state.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS_BASE) -o $@ tests/test_auth_state.c src/auth_state.c

preview-screenshots: $(BUILD_DIR)/mutara-greeter-preview
	@mkdir -p $(QA_DIR)
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-greeter-preview --preview $(QA_DIR)/phase1-greeter-normal.png
	NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
		$(BUILD_DIR)/mutara-greeter-preview --preview-error $(QA_DIR)/phase1-greeter-error.png

clean:
	rm -rf $(BUILD_DIR)
