CXX ?= g++
CC ?= cc
CXXFLAGS ?= -O3 -ffast-math -march=native
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror -Wno-deprecated-declarations -Wno-reorder -Wno-unused-parameter
CFLAGS ?= -O3 -ffast-math -march=native
CFLAGS += -std=gnu17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
CPPFLAGS += -Isrc -Itools/tu104-bar1-overlay -Ithird_party/font8x8
LDLIBS += -lm -ldl -lpthread -lvirt

BUILD_DIR := build
TARGET := $(BUILD_DIR)/winshipping
COMMON_SOURCES := $(shell find src -name '*.cpp' ! -path 'src/platform/*' -print)
PC_SOURCES := $(shell find src/platform/pc -name '*.cpp' -print)
SOURCES := $(COMMON_SOURCES) $(PC_SOURCES)
OBJECTS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))
DEPENDENCIES := $(OBJECTS:.o=.d)
LINUX_X11_PACKAGES := x11 xrender xfixes xcomposite xtst xext
LINUX_X11_CFLAGS = $(shell pkg-config --cflags $(LINUX_X11_PACKAGES))
LINUX_X11_LIBS = $(shell pkg-config --libs $(LINUX_X11_PACKAGES))
WAYLAND_PACKAGES := wayland-client
WAYLAND_CFLAGS = $(shell pkg-config --cflags $(WAYLAND_PACKAGES))
WAYLAND_LIBS = $(shell pkg-config --libs $(WAYLAND_PACKAGES))
WAYLAND_PROTOCOL_XML := third_party/wayland/wlr-layer-shell-unstable-v1.xml
WAYLAND_PROTOCOL_DIR := $(BUILD_DIR)/wayland-protocol
WAYLAND_PROTOCOL_HEADER := $(WAYLAND_PROTOCOL_DIR)/wlr-layer-shell-client-protocol.h
WAYLAND_PROTOCOL_CODE := $(WAYLAND_PROTOCOL_DIR)/wlr-layer-shell-protocol.c
WAYLAND_PROTOCOL_OBJECT := $(WAYLAND_PROTOCOL_DIR)/wlr-layer-shell-protocol.o
WAYLAND_XDG_CODE := $(WAYLAND_PROTOCOL_DIR)/xdg-shell-protocol.c
WAYLAND_XDG_OBJECT := $(WAYLAND_PROTOCOL_DIR)/xdg-shell-protocol.o
WAYLAND_PREVIEW := $(BUILD_DIR)/wayland-overlay-preview
LINUX_PLATFORM_SOURCES := $(shell find src/platform/linux -name '*.cpp' ! -path 'src/platform/linux/memory/MapHelper.cpp' ! -path 'src/platform/linux/agent/Entry.cpp' -print)
LINUX_SOURCES := $(COMMON_SOURCES) $(LINUX_PLATFORM_SOURCES) src/platform/ps4/agent/CommandWire.cpp src/platform/ps4/display/shell/runtime/VehicleFlightPlan.cpp
LINUX_OBJECTS := $(patsubst src/%.cpp,$(BUILD_DIR)/linux/%.o,$(LINUX_SOURCES))
LINUX_DEPENDENCIES := $(LINUX_OBJECTS:.o=.d)
LINUX_TARGET := $(BUILD_DIR)/winshipping-linux
LINUX_HELPER_OBJECT := $(BUILD_DIR)/linux-helper/MapHelper.o
LINUX_HELPER_DEPENDENCY := $(LINUX_HELPER_OBJECT:.o=.d)
LINUX_HELPER_TARGET := $(BUILD_DIR)/winshipping-map-helper
LINUX_X11_SMOKE := $(BUILD_DIR)/linux-x11-smoke
LINUX_DIRTY_IMAGE_TEST := $(BUILD_DIR)/linux-dirty-image-test
LINUX_MEMORY_TEST := $(BUILD_DIR)/linux-process-memory-test
LINUX_DIRECT_MEMORY_TEST := $(BUILD_DIR)/linux-direct-memory-test
LINUX_DIRECT_MEMORY_BENCHMARK := $(BUILD_DIR)/linux-direct-memory-benchmark
LINUX_MAPPER_SMOKE := $(BUILD_DIR)/linux-mapper-smoke
LINUX_AGENT_TARGET := $(BUILD_DIR)/libwinshipping-agent.so
LINUX_AGENT_TEST := $(BUILD_DIR)/linux-agent-test
LINUX_AGENT_GDB := $(BUILD_DIR)/linux-agent-gdb
LINUX_REFLECTED_CALL_TOOL := $(BUILD_DIR)/linux-reflected-call
LINUX_REFLECTED_CALL_PREFLIGHT_TEST := $(BUILD_DIR)/linux-reflected-call-preflight-test
LINUX_CALL_BENCHMARK := $(BUILD_DIR)/linux-call-benchmark
OVERLAY_DIR := tools/tu104-bar1-overlay
OVERLAY_PROTOCOL := $(OVERLAY_DIR)/box_stream_protocol.h
OVERLAY_RASTER := $(BUILD_DIR)/frame_raster.o

.PHONY: all pc linux linux-wayland-preview linux-memory-driver linux-mapper-helper linux-agent-preload-test stage-linux-agent linux-agent-driver linux-reflected-call-tool linux-call-benchmark ps4 ps4-host ps4-experimental-bridge clean test-pc test-linux-memory test-linux-x11 test-linux-dirty-image test-linux-flight-direction test-linux-mapper-live test-linux-agent test-linux-reflected-call-preflight test-retained test-native test-menu test-mouse test-items test-aim test-bones test-finite test-world test-chests test-box-frame
all: $(TARGET) $(LINUX_TARGET)
pc: $(TARGET)
linux: $(LINUX_TARGET)
linux-wayland-preview: $(WAYLAND_PREVIEW)
linux-memory-driver:
	$(MAKE) -C /lib/modules/$(shell uname -r)/build M=$(CURDIR)/src/platform/linux/memory/driver LLVM=1 modules
linux-mapper-helper: $(LINUX_HELPER_TARGET)
linux-agent-preload-test: $(LINUX_AGENT_TARGET)
stage-linux-agent: $(LINUX_AGENT_TARGET)
	sh tools/stage-linux-agent.sh
linux-agent-driver: $(LINUX_AGENT_GDB)
	$(MAKE) -C src/platform/linux/agent/driver
linux-reflected-call-tool: $(LINUX_REFLECTED_CALL_TOOL)
linux-call-benchmark: $(LINUX_CALL_BENCHMARK)
ps4: ps4-shell-menu
ps4-host: ps4-runner ps4-probe
ps4-experimental-bridge: ps4-native-menu-probe ps4-shellui-probe ps4-assets
test-pc: test-retained test-native test-menu test-mouse test-items test-aim test-bones test-finite test-world test-chests test-box-frame
test-linux-x11: linux $(LINUX_X11_SMOKE)
	./$(LINUX_X11_SMOKE) ./$(LINUX_TARGET)
test-linux-dirty-image: $(LINUX_DIRTY_IMAGE_TEST)
	./$(LINUX_DIRTY_IMAGE_TEST)
test-linux-flight-direction: $(BUILD_DIR)/linux-flight-direction-test
	./$(BUILD_DIR)/linux-flight-direction-test
test-linux-memory: $(LINUX_MEMORY_TEST)
	./$(LINUX_MEMORY_TEST)
test-linux-mapper-live: $(LINUX_HELPER_TARGET) $(LINUX_MAPPER_SMOKE)
	./$(LINUX_MAPPER_SMOKE) ./$(LINUX_HELPER_TARGET)
test-linux-agent: $(LINUX_AGENT_TARGET) $(LINUX_AGENT_TEST)
	./$(LINUX_AGENT_TEST) ./$(LINUX_AGENT_TARGET)
test-linux-reflected-call-preflight: $(LINUX_REFLECTED_CALL_PREFLIGHT_TEST)
	./$(LINUX_REFLECTED_CALL_PREFLIGHT_TEST)

$(TARGET): $(OBJECTS) $(OVERLAY_RASTER)
	$(CXX) $(CXXFLAGS) $(OBJECTS) $(OVERLAY_RASTER) $(LDLIBS) -o $@

$(LINUX_TARGET): $(LINUX_OBJECTS) $(OVERLAY_RASTER)
	$(CXX) $(CXXFLAGS) $(LINUX_OBJECTS) $(OVERLAY_RASTER) -lm -ldl -lpthread $(LINUX_X11_LIBS) -o $@

$(WAYLAND_PROTOCOL_HEADER): $(WAYLAND_PROTOCOL_XML) | $(BUILD_DIR)
	mkdir -p $(WAYLAND_PROTOCOL_DIR)
	wayland-scanner client-header $< $@

$(WAYLAND_PROTOCOL_CODE): $(WAYLAND_PROTOCOL_XML) | $(BUILD_DIR)
	mkdir -p $(WAYLAND_PROTOCOL_DIR)
	wayland-scanner private-code $< $@

$(WAYLAND_PROTOCOL_OBJECT): $(WAYLAND_PROTOCOL_CODE) $(WAYLAND_PROTOCOL_HEADER)
	$(CC) $(WAYLAND_CFLAGS) -I$(WAYLAND_PROTOCOL_DIR) $(CFLAGS) -c $< -o $@

$(WAYLAND_XDG_CODE): third_party/wayland/xdg-shell.xml | $(BUILD_DIR)
	mkdir -p $(WAYLAND_PROTOCOL_DIR)
	wayland-scanner private-code $< $@

$(WAYLAND_XDG_OBJECT): $(WAYLAND_XDG_CODE)
	$(CC) $(WAYLAND_CFLAGS) -I$(WAYLAND_PROTOCOL_DIR) $(CFLAGS) -c $< -o $@

$(WAYLAND_PREVIEW): tools/wayland-overlay-preview.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp $(WAYLAND_PROTOCOL_HEADER) $(WAYLAND_PROTOCOL_OBJECT) $(WAYLAND_XDG_OBJECT) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(WAYLAND_CFLAGS) -I$(WAYLAND_PROTOCOL_DIR) $(CXXFLAGS) tools/wayland-overlay-preview.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp $(WAYLAND_PROTOCOL_OBJECT) $(WAYLAND_XDG_OBJECT) $(WAYLAND_LIBS) -lm -o $@

$(BUILD_DIR)/linux/%.o: src/%.cpp $(OVERLAY_PROTOCOL) | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(LINUX_X11_CFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 -MMD -MP -c $< -o $@

$(BUILD_DIR)/linux/platform/linux/VehicleFlight.o $(BUILD_DIR)/linux/platform/linux/FlightDirection.o $(BUILD_DIR)/linux/platform/ps4/display/shell/runtime/VehicleFlightPlan.o: CXXFLAGS += -fno-fast-math

$(BUILD_DIR)/linux-flight-direction-test: tests/linux_flight_direction_test.cpp src/platform/linux/FlightDirection.cpp src/platform/linux/FlightDirection.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -fno-fast-math tests/linux_flight_direction_test.cpp src/platform/linux/FlightDirection.cpp -o $@

$(LINUX_HELPER_TARGET): $(LINUX_HELPER_OBJECT)
	$(CXX) $(CXXFLAGS) -static $(LINUX_HELPER_OBJECT) -o $@

$(LINUX_AGENT_TARGET): src/platform/linux/agent/Entry.cpp src/platform/linux/agent/Transport.cpp src/platform/ps4/agent/CommandWire.cpp src/platform/linux/agent/Transport.hpp src/platform/ps4/agent/CommandWire.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -fPIC -shared src/platform/linux/agent/Entry.cpp src/platform/linux/agent/Transport.cpp src/platform/ps4/agent/CommandWire.cpp -lpthread -o $@

$(LINUX_AGENT_TEST): tests/linux_agent_test.cpp src/platform/linux/AgentClient.cpp src/platform/linux/agent/Transport.cpp src/platform/ps4/agent/CommandWire.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ -lpthread -o $@

$(LINUX_AGENT_GDB): tools/linux-agent-gdb.c src/platform/linux/agent/driver/GrantIoctl.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) tools/linux-agent-gdb.c -o $@

$(LINUX_REFLECTED_CALL_TOOL): tools/linux-reflected-call.cpp src/platform/linux/call/CallPreflight.cpp src/platform/linux/call/ProcessIdentity.cpp src/platform/linux/call/CallDeviceRecovery.cpp src/platform/linux/call/ReflectedCallClient.cpp src/platform/linux/call/ReflectedFunctionResolver.cpp src/platform/linux/call/CallProtocol.h src/platform/linux/memory/LinuxDirectMemory.cpp src/names/UnrealNamePool.cpp src/names/NameCodec.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 tools/linux-reflected-call.cpp src/platform/linux/call/CallPreflight.cpp src/platform/linux/call/ProcessIdentity.cpp src/platform/linux/call/CallDeviceRecovery.cpp src/platform/linux/call/ReflectedCallClient.cpp src/platform/linux/call/ReflectedFunctionResolver.cpp src/platform/linux/memory/LinuxDirectMemory.cpp src/names/UnrealNamePool.cpp src/names/NameCodec.cpp -lpthread -o $@

$(LINUX_REFLECTED_CALL_PREFLIGHT_TEST): tests/linux_reflected_call_preflight_test.cpp src/platform/linux/call/CallPreflight.cpp src/platform/linux/call/ReflectedFunctionResolver.cpp src/names/UnrealNamePool.cpp src/names/NameCodec.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 tests/linux_reflected_call_preflight_test.cpp src/platform/linux/call/CallPreflight.cpp src/platform/linux/call/ReflectedFunctionResolver.cpp src/names/UnrealNamePool.cpp src/names/NameCodec.cpp -o $@

$(LINUX_CALL_BENCHMARK): tools/linux-call-benchmark.cpp src/platform/linux/call/CallBridge.cpp src/platform/linux/call/CallPreflight.cpp src/platform/linux/call/ProcessIdentity.cpp src/platform/linux/call/CallDeviceRecovery.cpp src/platform/linux/call/ReflectedCallClient.cpp src/platform/linux/call/ReflectedFunctionResolver.cpp src/platform/linux/call/CallProtocol.h src/platform/linux/memory/LinuxDirectMemory.cpp src/names/UnrealNamePool.cpp src/names/NameCodec.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 tools/linux-call-benchmark.cpp src/platform/linux/call/CallBridge.cpp src/platform/linux/call/CallPreflight.cpp src/platform/linux/call/ProcessIdentity.cpp src/platform/linux/call/CallDeviceRecovery.cpp src/platform/linux/call/ReflectedCallClient.cpp src/platform/linux/call/ReflectedFunctionResolver.cpp src/platform/linux/memory/LinuxDirectMemory.cpp src/names/UnrealNamePool.cpp src/names/NameCodec.cpp -lpthread -o $@

$(LINUX_HELPER_OBJECT): src/platform/linux/memory/MapHelper.cpp | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 -MMD -MP -c $< -o $@

$(LINUX_X11_SMOKE): tests/linux_x11_smoke.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(LINUX_X11_CFLAGS) $(CXXFLAGS) $< -lXtst -lX11 -o $@

$(LINUX_DIRTY_IMAGE_TEST): tests/x11_dirty_image_test.cpp src/platform/linux/X11DirtyImage.cpp src/platform/linux/X11DirtyImage.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/x11_dirty_image_test.cpp src/platform/linux/X11DirtyImage.cpp -o $@

$(LINUX_MEMORY_TEST): tests/linux_process_memory_test.cpp src/platform/linux/memory/LinuxProcessMemory.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ -lpthread -o $@

$(LINUX_DIRECT_MEMORY_TEST): tests/linux_direct_memory_test.cpp src/platform/linux/memory/LinuxDirectMemory.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 $^ -lpthread -o $@

$(LINUX_DIRECT_MEMORY_BENCHMARK): tests/linux_direct_memory_benchmark.cpp src/platform/linux/memory/LinuxDirectMemory.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_LINUX=1 $^ -lpthread -o $@

$(LINUX_MAPPER_SMOKE): tests/linux_mapper_smoke.cpp src/platform/linux/memory/LinuxProcessMemory.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ -lpthread -o $@

$(BUILD_DIR)/%.o: src/%.cpp $(OVERLAY_PROTOCOL) | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/math/Finite.o: CXXFLAGS += -fno-fast-math
$(BUILD_DIR)/linux/math/Finite.o: CXXFLAGS += -fno-fast-math

$(OVERLAY_RASTER): $(OVERLAY_DIR)/frame_raster.c $(OVERLAY_DIR)/frame_raster.h $(OVERLAY_PROTOCOL) $(OVERLAY_DIR)/weapon_icon_masks.h $(OVERLAY_DIR)/weapon_icon_ids.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/retained-overlay-test: tests/retained_overlay_test.cpp src/platform/pc/display/Tu104PersistentPlaneLogic.cpp src/ui/UiDrawList.cpp src/ui/LlamaMarkerData.hpp src/ui/BitmapFont.cpp src/ui/MenuFontData.hpp $(OVERLAY_RASTER) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/retained_overlay_test.cpp src/platform/pc/display/Tu104PersistentPlaneLogic.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp $(OVERLAY_RASTER) -o $@

test-retained: $(BUILD_DIR)/retained-overlay-test
	./$(BUILD_DIR)/retained-overlay-test

$(BUILD_DIR)/native-memory-test: tests/native_memory_test.cpp src/platform/pc/memory/NativeMemory.cpp src/platform/pc/memory/Dtb.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/native_memory_test.cpp src/platform/pc/memory/NativeMemory.cpp src/platform/pc/memory/Dtb.cpp -lpthread -o $@

test-native: $(BUILD_DIR)/native-memory-test
	./$(BUILD_DIR)/native-memory-test

$(BUILD_DIR)/menu-test: tests/menu_test.cpp src/ui/ControlMenu.cpp src/ui/ColorPicker.cpp src/ui/UiDrawList.cpp src/ui/LlamaMarkerData.hpp src/ui/BitmapFont.cpp src/ui/MenuFontData.hpp src/app/MenuSettings.cpp src/app/MenuSettingsDefaults.cpp src/platform/pc/ConfigPath.cpp src/input/AimKey.cpp src/aim/AimFov.cpp src/items/ItemRarityFilter.cpp src/items/ItemBlacklist.cpp src/items/ItemKeywordWhitelist.cpp src/overlay/Color.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/menu_test.cpp src/ui/ControlMenu.cpp src/ui/ColorPicker.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/app/MenuSettings.cpp src/app/MenuSettingsDefaults.cpp src/platform/pc/ConfigPath.cpp src/input/AimKey.cpp src/aim/AimFov.cpp src/items/ItemRarityFilter.cpp src/items/ItemBlacklist.cpp src/items/ItemKeywordWhitelist.cpp src/overlay/Color.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-menu: $(BUILD_DIR)/menu-test
	./$(BUILD_DIR)/menu-test

$(BUILD_DIR)/item-overlay-test: tests/item_overlay_test.cpp src/ui/ItemOverlay.cpp src/ui/ItemIconCatalog.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/ui/MenuFontData.hpp src/overlay/Color.cpp src/items/AmmoPickup.cpp src/items/ItemRarityFilter.cpp src/items/ItemKeywordWhitelist.cpp src/items/ItemTracerProjection.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/item_overlay_test.cpp src/ui/ItemOverlay.cpp src/ui/ItemIconCatalog.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/overlay/Color.cpp src/items/AmmoPickup.cpp src/items/ItemRarityFilter.cpp src/items/ItemKeywordWhitelist.cpp src/items/ItemTracerProjection.cpp $(BUILD_DIR)/math/Finite.o -o $@

$(BUILD_DIR)/weapon-definition-classifier-test: tests/weapon_definition_classifier_test.cpp tests/fakes/memory/NativeMemory.hpp src/items/WeaponDefinitionClassifier.cpp src/items/WeaponDefinitionClassifier.hpp | $(BUILD_DIR)
	$(CXX) -Itests/fakes $(CPPFLAGS) $(CXXFLAGS) tests/weapon_definition_classifier_test.cpp src/items/WeaponDefinitionClassifier.cpp -o $@

$(BUILD_DIR)/item-blacklist-test: tests/item_blacklist_test.cpp src/items/ItemBlacklist.cpp src/items/ItemBlacklist.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/item_blacklist_test.cpp src/items/ItemBlacklist.cpp -o $@

$(BUILD_DIR)/inventory-filter-test: tests/inventory_filter_test.cpp src/items/InventoryFilter.cpp src/items/InventoryFilter.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/inventory_filter_test.cpp src/items/InventoryFilter.cpp -o $@

test-items: $(BUILD_DIR)/item-overlay-test $(BUILD_DIR)/weapon-definition-classifier-test $(BUILD_DIR)/item-blacklist-test $(BUILD_DIR)/inventory-filter-test
	./$(BUILD_DIR)/item-overlay-test
	./$(BUILD_DIR)/weapon-definition-classifier-test
	./$(BUILD_DIR)/item-blacklist-test
	./$(BUILD_DIR)/inventory-filter-test

$(BUILD_DIR)/world-object-policy-test: tests/world_object_policy_test.cpp src/world/WorldObjectPolicy.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/world_object_policy_test.cpp src/world/WorldObjectPolicy.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o -o $@

$(BUILD_DIR)/world-object-overlay-test: tests/world_object_overlay_test.cpp src/ui/WorldObjectOverlay.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/overlay/Color.cpp src/world/VehicleTypes.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/world_object_overlay_test.cpp src/ui/WorldObjectOverlay.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/overlay/Color.cpp src/world/VehicleTypes.cpp -o $@

test-world: $(BUILD_DIR)/world-object-policy-test $(BUILD_DIR)/world-object-overlay-test
	./$(BUILD_DIR)/world-object-policy-test
	./$(BUILD_DIR)/world-object-overlay-test

$(BUILD_DIR)/chest-class-identity-test: tests/chest_class_identity_test.cpp src/chests/ChestClassIdentity.cpp src/chests/ChestClassIdentity.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/chest_class_identity_test.cpp src/chests/ChestClassIdentity.cpp -o $@

$(BUILD_DIR)/name-codec-test: tests/name_codec_test.cpp src/names/NameCodec.cpp src/names/NameCodec.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/name_codec_test.cpp src/names/NameCodec.cpp -o $@

test-chests: $(BUILD_DIR)/chest-class-identity-test $(BUILD_DIR)/name-codec-test
	./$(BUILD_DIR)/chest-class-identity-test
	./$(BUILD_DIR)/name-codec-test

$(BUILD_DIR)/finite-test: tests/finite_test.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/finite_test.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-finite: $(BUILD_DIR)/finite-test
	./$(BUILD_DIR)/finite-test

$(BUILD_DIR)/aim-policy-test: tests/aim_policy_test.cpp src/aim/AimBonePolicy.cpp src/aim/AimFov.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/aim_policy_test.cpp src/aim/AimBonePolicy.cpp src/aim/AimFov.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-aim: $(BUILD_DIR)/aim-policy-test
	./$(BUILD_DIR)/aim-policy-test

$(BUILD_DIR)/box-frame-test: tests/box_frame_test.cpp src/overlay/BoxFrame.cpp src/overlay/Color.cpp src/overlay/PlayerColor.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/box_frame_test.cpp src/overlay/BoxFrame.cpp src/overlay/Color.cpp -o $@

test-box-frame: $(BUILD_DIR)/box-frame-test
	./$(BUILD_DIR)/box-frame-test

$(BUILD_DIR)/bone-profile-test: tests/bone_profile_test.cpp src/bones/BoneProfile.cpp src/bones/BoneProfile.hpp src/Offsets.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/bone_profile_test.cpp src/bones/BoneProfile.cpp -o $@

test-bones: $(BUILD_DIR)/bone-profile-test
	./$(BUILD_DIR)/bone-profile-test

$(BUILD_DIR)/mouse-input-test: tests/mouse_input_test.cpp src/input/MouseMotion.cpp src/platform/pc/input/EvdevMouse.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/mouse_input_test.cpp src/input/MouseMotion.cpp src/platform/pc/input/EvdevMouse.cpp $(BUILD_DIR)/math/Finite.o -lvirt -o $@

test-mouse: $(BUILD_DIR)/mouse-input-test $(BUILD_DIR)/mouse-capture $(BUILD_DIR)/mouse-pattern-test
	./$(BUILD_DIR)/mouse-input-test
	./$(BUILD_DIR)/mouse-capture --self-test

$(BUILD_DIR)/mouse-capture: tools/mouse-capture.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/mouse-capture.cpp -o $@

$(BUILD_DIR)/mouse-pattern-test: tools/mouse-pattern-test.cpp src/input/MouseMotion.cpp src/platform/pc/input/EvdevMouse.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tools/mouse-pattern-test.cpp src/input/MouseMotion.cpp src/platform/pc/input/EvdevMouse.cpp $(BUILD_DIR)/math/Finite.o -lvirt -o $@

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -f $(OBJECTS) $(DEPENDENCIES) $(LINUX_OBJECTS) $(LINUX_DEPENDENCIES) $(LINUX_HELPER_OBJECT) $(LINUX_HELPER_DEPENDENCY) $(OVERLAY_RASTER) $(TARGET) $(LINUX_TARGET) $(LINUX_HELPER_TARGET) $(LINUX_AGENT_TARGET) $(LINUX_AGENT_TEST) $(LINUX_X11_SMOKE) $(LINUX_MEMORY_TEST) $(LINUX_MAPPER_SMOKE) $(LINUX_DIRECT_MEMORY_TEST) $(LINUX_DIRECT_MEMORY_BENCHMARK) $(WAYLAND_PREVIEW) $(WAYLAND_PROTOCOL_HEADER) $(WAYLAND_PROTOCOL_CODE) $(WAYLAND_PROTOCOL_OBJECT) $(WAYLAND_XDG_CODE) $(WAYLAND_XDG_OBJECT) $(BUILD_DIR)/linux-flight-direction-test $(BUILD_DIR)/retained-overlay-test $(BUILD_DIR)/native-memory-test $(BUILD_DIR)/menu-test $(BUILD_DIR)/item-overlay-test $(BUILD_DIR)/weapon-definition-classifier-test $(BUILD_DIR)/world-object-policy-test $(BUILD_DIR)/world-object-overlay-test $(BUILD_DIR)/chest-class-identity-test $(BUILD_DIR)/name-codec-test $(BUILD_DIR)/finite-test $(BUILD_DIR)/aim-policy-test $(BUILD_DIR)/bone-profile-test $(BUILD_DIR)/mouse-input-test $(BUILD_DIR)/mouse-capture $(BUILD_DIR)/mouse-pattern-test

-include $(DEPENDENCIES) $(LINUX_DEPENDENCIES) $(LINUX_HELPER_DEPENDENCY)
include mk/ps4.mk
