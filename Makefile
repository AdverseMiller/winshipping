CXX ?= g++
CC ?= cc
CXXFLAGS ?= -O3 -march=native
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror -Wno-deprecated-declarations -Wno-reorder -Wno-unused-parameter
CFLAGS ?= -O3 -march=native
CFLAGS += -std=gnu17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
CPPFLAGS += -Isrc -Itools/tu104-bar1-overlay -Ithird_party/font8x8
LDLIBS += -lm -ldl -lpthread -lvirt

BUILD_DIR := build
TARGET := $(BUILD_DIR)/winshipping
SOURCES := $(shell find src -name '*.cpp' -print)
OBJECTS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))
DEPENDENCIES := $(OBJECTS:.o=.d)
OVERLAY_DIR := tools/tu104-bar1-overlay
OVERLAY_PROTOCOL := $(OVERLAY_DIR)/box_stream_protocol.h
OVERLAY_RASTER := $(BUILD_DIR)/frame_raster.o

.PHONY: all clean test-retained test-native test-menu test-mouse
all: $(TARGET)

$(TARGET): $(OBJECTS) $(OVERLAY_RASTER)
	$(CXX) $(CXXFLAGS) $(OBJECTS) $(OVERLAY_RASTER) $(LDLIBS) -o $@

$(BUILD_DIR)/%.o: src/%.cpp $(OVERLAY_PROTOCOL) | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OVERLAY_RASTER): $(OVERLAY_DIR)/frame_raster.c $(OVERLAY_DIR)/frame_raster.h $(OVERLAY_PROTOCOL) $(OVERLAY_DIR)/weapon_icon_masks.h $(OVERLAY_DIR)/weapon_icon_ids.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/retained-overlay-test: tests/retained_overlay_test.cpp src/overlay/native/Tu104PersistentPlaneLogic.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp $(OVERLAY_RASTER) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/retained_overlay_test.cpp src/overlay/native/Tu104PersistentPlaneLogic.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp $(OVERLAY_RASTER) -o $@

test-retained: $(BUILD_DIR)/retained-overlay-test
	./$(BUILD_DIR)/retained-overlay-test

$(BUILD_DIR)/native-memory-test: tests/native_memory_test.cpp src/memory/NativeMemory.cpp src/memory/Dtb.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/native_memory_test.cpp src/memory/NativeMemory.cpp src/memory/Dtb.cpp -lpthread -o $@

test-native: $(BUILD_DIR)/native-memory-test
	./$(BUILD_DIR)/native-memory-test

$(BUILD_DIR)/menu-test: tests/menu_test.cpp src/ui/ControlMenu.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/app/MenuSettings.cpp src/overlay/Color.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/menu_test.cpp src/ui/ControlMenu.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/app/MenuSettings.cpp src/overlay/Color.cpp -o $@

test-menu: $(BUILD_DIR)/menu-test
	./$(BUILD_DIR)/menu-test

$(BUILD_DIR)/mouse-input-test: tests/mouse_input_test.cpp src/input/MouseMotion.cpp src/input/EvdevMouse.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/mouse_input_test.cpp src/input/MouseMotion.cpp src/input/EvdevMouse.cpp -lvirt -o $@

test-mouse: $(BUILD_DIR)/mouse-input-test $(BUILD_DIR)/mouse-capture $(BUILD_DIR)/mouse-pattern-test
	./$(BUILD_DIR)/mouse-input-test
	./$(BUILD_DIR)/mouse-capture --self-test

$(BUILD_DIR)/mouse-capture: tools/mouse-capture.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/mouse-capture.cpp -o $@

$(BUILD_DIR)/mouse-pattern-test: tools/mouse-pattern-test.cpp src/input/MouseMotion.cpp src/input/EvdevMouse.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/mouse-pattern-test.cpp src/input/MouseMotion.cpp src/input/EvdevMouse.cpp -lvirt -o $@

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -f $(OBJECTS) $(DEPENDENCIES) $(OVERLAY_RASTER) $(TARGET) $(BUILD_DIR)/retained-overlay-test $(BUILD_DIR)/native-memory-test $(BUILD_DIR)/menu-test $(BUILD_DIR)/mouse-input-test $(BUILD_DIR)/mouse-capture $(BUILD_DIR)/mouse-pattern-test

-include $(DEPENDENCIES)
