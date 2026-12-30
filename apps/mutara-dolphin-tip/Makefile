CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror -fPIC
BUILD_DIR ?= $(or $(MUTARA_BUILD_TMP),/tmp)/mutara-dolphin-tip-build

QT5_CORE_SO ?= /lib/x86_64-linux-gnu/libQt5Core.so.5
SO_OUT := $(BUILD_DIR)/libmutara-dolphin-places-tip.so
TEST_BIN := $(BUILD_DIR)/test_places_tip

.PHONY: all release test clean

all: release

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(SO_OUT): src/places_tip.cpp src/places_tip.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -shared -o $@ src/places_tip.cpp -ldl

release: $(SO_OUT)

$(TEST_BIN): tests/test_places_tip.cpp $(SO_OUT) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/test_places_tip.cpp $(SO_OUT) -Wl,--no-as-needed $(QT5_CORE_SO) -Wl,--as-needed -ldl -Wl,-rpath,$(BUILD_DIR)

test: $(TEST_BIN)
	$(TEST_BIN) $(SO_OUT)

clean:
	rm -rf $(BUILD_DIR)
