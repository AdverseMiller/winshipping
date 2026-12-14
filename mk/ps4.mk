PS4_BUILD_DIR := $(BUILD_DIR)/ps4
PS4_PAYLOAD_SDK ?= $(abspath ../../ps4-goldhen-rebuild/deps/ps4-payload-sdk)
PS4_PAYLOAD_LINKER := $(PS4_PAYLOAD_SDK)/libPS4/linker.x
PS4_HOST_PROBE := $(PS4_BUILD_DIR)/winshipping-ps4-probe
PS4_HOST_RUNNER := $(PS4_BUILD_DIR)/winshipping-ps4-host-probe
PS4_PAYLOAD_SMOKE := $(PS4_BUILD_DIR)/winshipping-ps4-link-smoke.elf
PS4_READ_PLAN_TEST := $(PS4_BUILD_DIR)/ps4-read-plan-test
PS4_WORLD_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-world-probe-test
PS4_PAD_INPUT_TEST := $(PS4_BUILD_DIR)/ps4-pad-input-test
PS4_MENU_SESSION_TEST := $(PS4_BUILD_DIR)/ps4-menu-session-test
PS4_NATIVE_MEMORY_TEST := $(PS4_BUILD_DIR)/ps4-native-memory-test
PS4_PS4DEBUG_MEMORY_TEST := $(PS4_BUILD_DIR)/ps4-ps4debug-memory-test
PS4_PLAYER_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-player-probe-test
PS4_PLAYER_CONTEXT_TEST := $(PS4_BUILD_DIR)/ps4-player-context-probe-test
PS4_MESH_BOUNDS_TEST := $(PS4_BUILD_DIR)/ps4-mesh-bounds-probe-test
PS4_PLAYER_PREVIEW_TEST := $(PS4_BUILD_DIR)/ps4-player-preview-test
PS4_PICKUP_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-pickup-probe-test
PS4_PICKUP_PREVIEW_TEST := $(PS4_BUILD_DIR)/ps4-pickup-preview-test
PS4_ACTOR_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-actor-probe-test
PS4_ACTOR_PREVIEW_TEST := $(PS4_BUILD_DIR)/ps4-actor-preview-test
PS4_ACTOR_MARKERS_TEST := $(PS4_BUILD_DIR)/ps4-actor-markers-test
PS4_FRAME_TRANSPORT_TEST := $(PS4_BUILD_DIR)/ps4-frame-transport-test
PS4_FRAME_WIRE_C_TEST := $(PS4_BUILD_DIR)/ps4-frame-wire-c-test
PS4_PAD_READ_TEST := $(PS4_BUILD_DIR)/ps4-pad-read-test
PS4_RASTER_FRAME_TEST := $(PS4_BUILD_DIR)/ps4-raster-frame-test
PS4_RASTER_WIRE_C_TEST := $(PS4_BUILD_DIR)/ps4-raster-wire-c-test
PS4_SHELL_FRAME_READ_TEST := $(PS4_BUILD_DIR)/ps4-shell-frame-read-test
PS4_SHELL_RETAINED_CANVAS_TEST := $(PS4_BUILD_DIR)/ps4-shell-retained-canvas-test
PS4_SHELL_MENU_PLACEMENT_TEST := $(PS4_BUILD_DIR)/ps4-shell-menu-placement-test
PS4_SHELL_PAD_QUEUE_TEST := $(PS4_BUILD_DIR)/ps4-shell-pad-queue-test
PS4_SHELL_REMOTE_TARGET_TEST := $(PS4_BUILD_DIR)/ps4-shell-remote-target-test
PS4_SHELL_SENDER_FRAME_TEST := $(PS4_BUILD_DIR)/ps4-shell-sender-frame-test
PS4_SHELL_FRAME_EVENT_MAILBOX_TEST := $(PS4_BUILD_DIR)/ps4-shell-frame-event-mailbox-test
PS4_SHELL_UPDATE_INSPECT_TEST := $(PS4_BUILD_DIR)/ps4-shell-update-inspect-test
PS4_SHELL_LOG_TEST := $(PS4_BUILD_DIR)/ps4-shell-log-test
PS4_SCENE_COMPOSER_TEST := $(PS4_BUILD_DIR)/ps4-scene-composer-test
PS4_IPC_STREAM_TEST := $(PS4_BUILD_DIR)/ps4-ipc-stream-test
PS4_LOOPBACK_FRAME_SINK_TEST := $(PS4_BUILD_DIR)/ps4-loopback-frame-sink-test
PS4_LATEST_FRAME_MAILBOX_TEST := $(PS4_BUILD_DIR)/ps4-latest-frame-mailbox-test
PS4_RUNTIME_THREAD_OWNERSHIP_TEST := $(PS4_BUILD_DIR)/ps4-runtime-thread-ownership-test
PS4_SHELL_SINGLETON_TEST := $(PS4_BUILD_DIR)/ps4-shell-singleton-test
PS4_SHELL_ENTRY_TEST := $(PS4_BUILD_DIR)/ps4-shell-entry-test
PS4_SHELL_LOADER_POLICY_TEST := $(PS4_BUILD_DIR)/ps4-shell-loader-policy-test
PS4_DEBUG_LOG_TEST := $(PS4_BUILD_DIR)/ps4-debug-log-test
PS4_OVERLAY_BACKEND_TEST := $(PS4_BUILD_DIR)/ps4-overlay-backend-test
PS4_RUNTIME_SESSION_TEST := $(PS4_BUILD_DIR)/ps4-runtime-session-test
PS4_RUNTIME_CAPTURE_TEST := $(PS4_BUILD_DIR)/ps4-runtime-capture-test
PS4_RUNTIME_ACTOR_MARKERS_TEST := $(PS4_BUILD_DIR)/ps4-runtime-actor-markers-test
PS4_RUNTIME_PRESENTER_REGISTRATION_TEST := $(PS4_BUILD_DIR)/ps4-runtime-presenter-registration-test
PS4_RUNTIME_DISPLAY_GATE_TEST := $(PS4_BUILD_DIR)/ps4-runtime-display-gate-test
PS4_EXECUTABLE_GUARD_CADENCE_TEST := $(PS4_BUILD_DIR)/ps4-executable-guard-cadence-test
PS4_LATEST_CALL_MAILBOX_TEST := $(PS4_BUILD_DIR)/ps4-latest-call-mailbox-test
PS4_RUNTIME_ITEMS_TEST := $(PS4_BUILD_DIR)/ps4-runtime-items-test
PS4_PLAYER_BOX_SELECTION_TEST := $(PS4_BUILD_DIR)/ps4-player-box-selection-test
PS4_RUNTIME_PICKUP_CACHE_TEST := $(PS4_BUILD_DIR)/ps4-runtime-pickup-cache-test
PS4_RUNTIME_FRAME_SCHEDULE_TEST := $(PS4_BUILD_DIR)/ps4-runtime-frame-schedule-test
PS4_INGAME_COMPOSITOR_TEST := $(PS4_BUILD_DIR)/ps4-ingame-compositor-test
PS4_GNM_DESCRIPTORS_TEST := $(PS4_BUILD_DIR)/ps4-gnm-descriptors-test
PS4_GNM_PM4_TEST := $(PS4_BUILD_DIR)/ps4-gnm-pm4-test
PS4_GNM_FLIP_TAIL_TEST := $(PS4_BUILD_DIR)/ps4-gnm-flip-tail-test
PS4_GNM_TAIL_OBSERVATION_TEST := $(PS4_BUILD_DIR)/ps4-gnm-tail-observation-test
PS4_GNM_INTEGRATED_PLAN_TEST := $(PS4_BUILD_DIR)/ps4-gnm-integrated-plan-test
PS4_GNM_INTEGRATED_PACKET_TEST := $(PS4_BUILD_DIR)/ps4-gnm-integrated-packet-test
PS4_GNM_INTEGRATED_OVERLAY_TEST := $(PS4_BUILD_DIR)/ps4-gnm-integrated-overlay-test
PS4_GNM_FRAME_PRESENTER_TEST := $(PS4_BUILD_DIR)/ps4-gnm-frame-presenter-test
PS4_GNM_TERMINAL_BUILD_SOURCES := src/platform/ps4/display/ingame/GnmTerminalPacketMaterialization.cpp src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp
PS4_GNM_MEMORY_TEST := $(PS4_BUILD_DIR)/ps4-gnm-memory-test
PS4_GNM_PUBLISH_POLICY_TEST := $(PS4_BUILD_DIR)/ps4-gnm-publish-policy-test
PS4_GNM_RESOURCE_OWNER_TEST := $(PS4_BUILD_DIR)/ps4-gnm-resource-owner-test
PS4_GNM_SLOT_RETIREMENT_TEST := $(PS4_BUILD_DIR)/ps4-gnm-slot-retirement-test
PS4_RELRO_SLOT_HOOK_TEST := $(PS4_BUILD_DIR)/ps4-relro-slot-hook-test
PS4_PASSIVE_IMPORT_INSPECTION_TEST := $(PS4_BUILD_DIR)/ps4-passive-import-inspection-test
PS4_NATIVE_PASSIVE_IMPORT_INSPECTION_TEST := $(PS4_BUILD_DIR)/ps4-native-passive-import-inspection-test
PS4_FRAME_MAILBOX_TEST := $(PS4_BUILD_DIR)/ps4-frame-mailbox-test
PS4_FRAME_PLAN_HANDOFF_TEST := $(PS4_BUILD_DIR)/ps4-frame-plan-handoff-test
PS4_VIDEOOUT_MANAGER_TEST := $(PS4_BUILD_DIR)/ps4-videoout-manager-test
PS4_VIDEOOUT_HOST_COMMAND_TEST := $(PS4_BUILD_DIR)/ps4-videoout-host-command-test
PS4_GNM_IMPORT_HOST_COMMAND_TEST := $(PS4_BUILD_DIR)/ps4-gnm-import-host-command-test
PS4_AS ?= as
PS4_LD ?= ld

.PHONY: test-ps4-gnm-integrated-packet
.PHONY: test-ps4-gnm-integrated-overlay
.PHONY: test-ps4-gnm-frame-presenter
.PHONY: test-ps4-ps4debug-memory
.PHONY: test-ps4-loopback-frame-sink
.PHONY: test-ps4-latest-frame-mailbox
.PHONY: test-ps4-runtime-thread-ownership
.PHONY: test-ps4-shell-singleton test-ps4-shell-entry test-ps4-shell-loader-policy
.PHONY: test-ps4-debug-log test-ps4-shell-frame-event-mailbox test-ps4-shell-update-inspect
.PHONY: test-ps4-gnm-import-host-command
.PHONY: test-ps4-passive-import-inspection test-ps4-native-passive-import-inspection ps4-passive-import-inspection-compile
.PHONY: test-ps4-mesh-bounds

.PHONY: ps4-probe ps4-runner ps4-payload-smoke ps4-prx-link-probe ps4-native-menu-probe ps4-menu-link-probe ps4-videoout-trace ps4-videoout-resolve ps4-shellui-probe ps4-shell-menu ps4-shellui-trigger ps4-native-snapshot-probe ps4-assets test-ps4 test-ps4-assets test-ps4-import-slot-audit test-ps4-plugin-config test-ps4-retired-payloads test-ps4-ingame test-ps4-gnm-descriptors test-ps4-gnm-pm4 test-ps4-gnm-flip-tail test-ps4-gnm-integrated-plan test-ps4-gnm-memory test-ps4-gnm-slot-retirement test-ps4-relro-slot-hook test-ps4-frame-mailbox test-ps4-frame-plan-handoff test-ps4-videoout-manager test-ps4-videoout-host-command test-ps4-reads test-ps4-world test-ps4-pad test-ps4-menu test-ps4-native-memory test-ps4-players test-ps4-context test-ps4-preview test-ps4-player-box-selection test-ps4-pickups test-ps4-actors test-ps4-actor-markers test-ps4-frame-transport test-ps4-pad-read test-ps4-raster-frame test-ps4-shell-frame-read test-ps4-shell-log test-ps4-scene-composer test-ps4-ipc-stream test-ps4-overlay-backend test-ps4-runtime-session test-ps4-runtime-capture test-ps4-runtime-presenter-registration test-ps4-runtime-items test-ps4-runtime-pickup-cache test-ps4-runtime-frame-schedule

test-ps4: test-ps4-build-startup-invariant test-ps4-assets test-ps4-import-slot-audit test-ps4-plugin-config test-ps4-retired-payloads test-ps4-ingame test-ps4-gnm-descriptors test-ps4-gnm-pm4 test-ps4-gnm-flip-tail test-ps4-gnm-integrated-plan test-ps4-gnm-memory test-ps4-gnm-slot-retirement test-ps4-relro-slot-hook test-ps4-frame-mailbox test-ps4-videoout-manager test-ps4-videoout-host-command test-ps4-reads test-ps4-world test-ps4-pad test-ps4-menu test-ps4-native-memory test-ps4-players test-ps4-context test-ps4-preview test-ps4-player-box-selection test-ps4-pickups test-ps4-actors test-ps4-actor-markers test-ps4-frame-transport test-ps4-pad-read test-ps4-raster-frame test-ps4-shell-frame-read test-ps4-shell-log test-ps4-scene-composer test-ps4-ipc-stream test-ps4-overlay-backend test-ps4-runtime-session test-ps4-runtime-capture test-ps4-runtime-presenter-registration test-ps4-runtime-items test-ps4-runtime-pickup-cache test-ps4-runtime-frame-schedule

test-ps4: test-ps4-gnm-integrated-packet
test-ps4: test-ps4-gnm-integrated-overlay
test-ps4: test-ps4-gnm-frame-presenter
test-ps4: test-ps4-passive-import-inspection
test-ps4: test-ps4-native-passive-import-inspection
test-ps4: test-ps4-ps4debug-memory
test-ps4: test-ps4-loopback-frame-sink
test-ps4: test-ps4-latest-frame-mailbox
test-ps4: test-ps4-runtime-thread-ownership
test-ps4: test-ps4-shell-singleton test-ps4-shell-entry test-ps4-shell-loader-policy
test-ps4: test-ps4-shell-load-policy
test-ps4: test-ps4-frame-plan-handoff
test-ps4: test-ps4-debug-log
test-ps4: test-ps4-shell-frame-event-mailbox
test-ps4: test-ps4-shell-update-inspect
test-ps4: test-ps4-shell-update-chain
test-ps4: test-ps4-shell-update-callback
test-ps4: test-ps4-shell-auto-worker
test-ps4: test-ps4-shell-retained-canvas
test-ps4: test-ps4-shell-menu-tile-buffers
test-ps4: test-ps4-shell-menu-placement
test-ps4: test-ps4-shell-menu-config
test-ps4: test-ps4-menu-native-config-io
test-ps4: test-ps4-shell-pad-queue
test-ps4: test-ps4-shell-remote-target
test-ps4: test-ps4-shell-shared-menu
test-ps4: test-ps4-shell-sender-frame
test-ps4: test-ps4-shell-module-query
test-ps4: test-ps4-shellui-monitor
test-ps4: test-ps4-runtime-display-gate
test-ps4: test-ps4-executable-guard-cadence
test-ps4: test-ps4-latest-call-mailbox
test-ps4: test-ps4-runtime-actor-markers
test-ps4: test-ps4-gnm-tail-observation
test-ps4: test-ps4-mesh-bounds

.PHONY: test-ps4-runtime-display-gate
.PHONY: test-ps4-executable-guard-cadence
.PHONY: test-ps4-latest-call-mailbox

$(PS4_LATEST_CALL_MAILBOX_TEST): tests/ps4_latest_call_mailbox_test.cpp src/platform/ps4/agent/LatestCallMailbox.cpp src/platform/ps4/agent/LatestCallMailbox.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_latest_call_mailbox_test.cpp src/platform/ps4/agent/LatestCallMailbox.cpp -o $@

test-ps4-latest-call-mailbox: $(PS4_LATEST_CALL_MAILBOX_TEST)
	./$(PS4_LATEST_CALL_MAILBOX_TEST)

$(PS4_EXECUTABLE_GUARD_CADENCE_TEST): tests/ps4_executable_guard_cadence_test.cpp src/platform/ps4/game/ExecutableGuardCadence.cpp src/platform/ps4/game/ExecutableGuardCadence.hpp src/platform/ps4/game/TargetGuard.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_executable_guard_cadence_test.cpp src/platform/ps4/game/ExecutableGuardCadence.cpp -o $@

test-ps4-executable-guard-cadence: $(PS4_EXECUTABLE_GUARD_CADENCE_TEST)
	./$(PS4_EXECUTABLE_GUARD_CADENCE_TEST)

$(PS4_RUNTIME_DISPLAY_GATE_TEST): tests/ps4_runtime_display_gate_test.cpp src/platform/ps4/game/RuntimeDisplayGate.cpp src/platform/ps4/game/RuntimeDisplayGate.hpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/game/RuntimePresenterRegistration.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_runtime_display_gate_test.cpp src/platform/ps4/game/RuntimeDisplayGate.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp -o $@

test-ps4-runtime-display-gate: $(PS4_RUNTIME_DISPLAY_GATE_TEST)
	./$(PS4_RUNTIME_DISPLAY_GATE_TEST)
test-ps4: test-ps4-gnm-import-host-command

$(PS4_SHELL_UPDATE_INSPECT_TEST): tests/ps4_shell_update_inspect_test.c src/platform/ps4/display/shell/ShellUpdateHook.c src/platform/ps4/display/shell/ShellUpdateHook.h tests/shell_loader_fakes/orbis/libkernel.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -Itests/shell_loader_fakes tests/ps4_shell_update_inspect_test.c src/platform/ps4/display/shell/ShellUpdateHook.c -o $@

test-ps4-shell-update-inspect: $(PS4_SHELL_UPDATE_INSPECT_TEST)
	./$(PS4_SHELL_UPDATE_INSPECT_TEST)

$(PS4_BUILD_DIR)/ps4-shell-update-chain-test: tests/ps4_shell_update_chain_test.c src/platform/ps4/display/shell/ShellUpdateChain.c src/platform/ps4/display/shell/ShellUpdateChain.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_update_chain_test.c src/platform/ps4/display/shell/ShellUpdateChain.c -o $@

.PHONY: test-ps4-shell-update-chain
test-ps4-shell-update-chain: $(PS4_BUILD_DIR)/ps4-shell-update-chain-test
	./$(PS4_BUILD_DIR)/ps4-shell-update-chain-test

$(PS4_BUILD_DIR)/ps4-shell-update-callback-test: tests/ps4_shell_update_callback_test.c src/platform/ps4/display/shell/ShellUpdateInstall.c src/platform/ps4/display/shell/ShellUpdateHook.h tests/shell_loader_fakes/orbis/libkernel.h src/platform/ps4/display/shell/ShellUpdateChain.c | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -Itests/shell_loader_fakes tests/ps4_shell_update_callback_test.c src/platform/ps4/display/shell/ShellUpdateChain.c -o $@

.PHONY: test-ps4-shell-update-callback
test-ps4-shell-update-callback: $(PS4_BUILD_DIR)/ps4-shell-update-callback-test
	./$(PS4_BUILD_DIR)/ps4-shell-update-callback-test

$(PS4_BUILD_DIR)/ps4-shell-short-protect-test: tests/ps4_shell_update_callback_test.c src/platform/ps4/display/shell/ShellUpdateInstall.c src/platform/ps4/display/shell/ShellUpdateHook.h tests/shell_loader_fakes/orbis/libkernel.h src/platform/ps4/display/shell/ShellUpdateChain.c | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -DWINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT=1 -Itests/shell_loader_fakes tests/ps4_shell_update_callback_test.c src/platform/ps4/display/shell/ShellUpdateChain.c -o $@

.PHONY: test-ps4-shell-short-protect
test-ps4-shell-short-protect: $(PS4_BUILD_DIR)/ps4-shell-short-protect-test
	./$(PS4_BUILD_DIR)/ps4-shell-short-protect-test

test-ps4: test-ps4-shell-short-protect

$(PS4_BUILD_DIR)/ps4-shell-max-protect-test: tests/ps4_shell_update_callback_test.c src/platform/ps4/display/shell/ShellUpdateInstall.c src/platform/ps4/display/shell/ShellUpdateHook.h src/platform/ps4/display/shell/ShellPs4debugProtect.h tests/shell_loader_fakes/orbis/libkernel.h src/platform/ps4/display/shell/ShellUpdateChain.c | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -DWINSHIPPING_SHELL_PS4DEBUG_PROTECT=1 -Itests/shell_loader_fakes tests/ps4_shell_update_callback_test.c src/platform/ps4/display/shell/ShellUpdateChain.c -o $@

.PHONY: test-ps4-shell-max-protect
test-ps4-shell-max-protect: $(PS4_BUILD_DIR)/ps4-shell-max-protect-test
	./$(PS4_BUILD_DIR)/ps4-shell-max-protect-test

test-ps4: test-ps4-shell-max-protect

$(PS4_BUILD_DIR)/ps4-shell-auto-worker-test: tests/ps4_shell_auto_worker_test.c src/platform/ps4/display/shell/Entry.c src/platform/ps4/display/shell/ShellUpdateHook.h tests/shell_loader_fakes/orbis/libkernel.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -Itests/shell_loader_fakes tests/ps4_shell_auto_worker_test.c -o $@

.PHONY: test-ps4-shell-auto-worker
test-ps4-shell-auto-worker: $(PS4_BUILD_DIR)/ps4-shell-auto-worker-test
	./$(PS4_BUILD_DIR)/ps4-shell-auto-worker-test

.PHONY: test-ps4-shellui-monitor
test-ps4-shellui-monitor: tools/ps4_shellui_monitor.py tests/ps4_shellui_monitor_test.py
	python3 -m unittest tests/ps4_shellui_monitor_test.py

.PHONY: test-ps4-shell-load-policy
$(PS4_BUILD_DIR)/ps4-shell-load-policy-test: tests/ps4_shell_load_policy_test.c src/platform/ps4/display/shell/load/ShellLoadPolicy.c src/platform/ps4/display/shell/load/ShellLoadPolicy.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_load_policy_test.c src/platform/ps4/display/shell/load/ShellLoadPolicy.c -o $@

test-ps4-shell-load-policy: $(PS4_BUILD_DIR)/ps4-shell-load-policy-test
	./$(PS4_BUILD_DIR)/ps4-shell-load-policy-test

$(PS4_SHELL_FRAME_EVENT_MAILBOX_TEST): tests/ps4_shell_frame_event_mailbox_test.c src/platform/ps4/display/shell/FrameEventMailbox.c src/platform/ps4/display/shell/FrameEventMailbox.h src/platform/ps4/display/shell/FrameRead.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_frame_event_mailbox_test.c src/platform/ps4/display/shell/FrameEventMailbox.c -pthread -o $@

test-ps4-shell-frame-event-mailbox: $(PS4_SHELL_FRAME_EVENT_MAILBOX_TEST)
	./$(PS4_SHELL_FRAME_EVENT_MAILBOX_TEST)

$(PS4_SHELL_RETAINED_CANVAS_TEST): tests/ps4_shell_retained_canvas_test.c src/platform/ps4/display/shell/RetainedCanvas.c src/platform/ps4/display/shell/RetainedCanvas.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_retained_canvas_test.c src/platform/ps4/display/shell/RetainedCanvas.c -o $@

.PHONY: test-ps4-shell-retained-canvas
test-ps4-shell-retained-canvas: $(PS4_SHELL_RETAINED_CANVAS_TEST)
	./$(PS4_SHELL_RETAINED_CANVAS_TEST)

.PHONY: test-ps4-shell-menu-tile-buffers
test-ps4-shell-menu-tile-buffers:
	bash tests/test_ps4_shell_menu_tile_buffers.sh

$(PS4_SHELL_MENU_PLACEMENT_TEST): tests/ps4_shell_menu_placement_test.c src/platform/ps4/display/shell/ShellMenuPlacement.c src/platform/ps4/display/shell/ShellMenuPlacement.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_menu_placement_test.c src/platform/ps4/display/shell/ShellMenuPlacement.c -o $@

.PHONY: test-ps4-shell-menu-placement
test-ps4-shell-menu-placement: $(PS4_SHELL_MENU_PLACEMENT_TEST)
	./$(PS4_SHELL_MENU_PLACEMENT_TEST)

.PHONY: test-ps4-shell-menu-config
test-ps4-shell-menu-config:
	bash tests/run_ps4_shell_menu_config_test.sh

.PHONY: test-ps4-menu-native-config-io
test-ps4-menu-native-config-io:
	bash tests/run_ps4_menu_native_config_io_test.sh

$(PS4_SHELL_PAD_QUEUE_TEST): tests/ps4_shell_pad_queue_test.c src/platform/ps4/display/shell/ShellPadQueue.c src/platform/ps4/display/shell/ShellPadQueue.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_pad_queue_test.c src/platform/ps4/display/shell/ShellPadQueue.c -pthread -o $@

.PHONY: test-ps4-shell-pad-queue
test-ps4-shell-pad-queue: $(PS4_SHELL_PAD_QUEUE_TEST)
	./$(PS4_SHELL_PAD_QUEUE_TEST)

$(PS4_SHELL_REMOTE_TARGET_TEST): tests/ps4_shell_remote_target_test.cpp src/platform/ps4/display/shell/runtime/RemoteTarget.cpp src/platform/ps4/display/shell/runtime/RemoteTarget.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_shell_remote_target_test.cpp src/platform/ps4/display/shell/runtime/RemoteTarget.cpp -o $@

.PHONY: test-ps4-shell-remote-target
test-ps4-shell-remote-target: $(PS4_SHELL_REMOTE_TARGET_TEST)
	./$(PS4_SHELL_REMOTE_TARGET_TEST)

.PHONY: test-ps4-shell-shared-menu
test-ps4-shell-shared-menu:
	bash tests/run_ps4_shell_shared_menu_test.sh

$(PS4_SHELL_SENDER_FRAME_TEST): tests/ps4_shell_sender_frame_test.c src/platform/ps4/display/shell/send/FramePattern.c src/platform/ps4/display/shell/send/FramePattern.h src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror tests/ps4_shell_sender_frame_test.c src/platform/ps4/display/shell/send/FramePattern.c -o $@

.PHONY: test-ps4-shell-sender-frame
test-ps4-shell-sender-frame: $(PS4_SHELL_SENDER_FRAME_TEST)
	./$(PS4_SHELL_SENDER_FRAME_TEST)

.PHONY: test-ps4-shell-module-query
test-ps4-shell-module-query: tools/ps4_shellui_module_query.py tests/ps4_shell_module_query_test.py
	python3 -m unittest tests/ps4_shell_module_query_test.py

$(PS4_DEBUG_LOG_TEST): tests/ps4_debug_log_test.cpp src/platform/ps4/game/DebugLog.hpp tests/fakes/orbis/libkernel.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Itests/fakes tests/ps4_debug_log_test.cpp -o $@

test-ps4-debug-log: $(PS4_DEBUG_LOG_TEST)
	./$(PS4_DEBUG_LOG_TEST)

ps4-probe: $(PS4_HOST_PROBE)

ps4-runner: $(PS4_HOST_RUNNER)

ps4-assets:
	python3 tools/package-ps4-assets.py

test-ps4-assets:
	python3 tests/ps4_asset_bundle_test.py
	python3 tests/ps4_embedded_icons_test.py

test-ps4-import-slot-audit:
	python3 tests/ps4_import_slot_audit_test.py

test-ps4-plugin-config:
	python3 tests/ps4_plugin_config_test.py

test-ps4-retired-payloads:
	src/platform/ps4/game/trigger/test-disabled-build.sh
	src/platform/ps4/display/loader/test-game-precheck-build.sh
	bash src/platform/ps4/display/shell/trigger/test-disabled-build.sh

$(PS4_FRAME_MAILBOX_TEST): tests/ps4_frame_mailbox_test.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/display/ingame/FrameMailbox.hpp src/platform/ps4/game/FrameMailboxSink.cpp src/platform/ps4/game/FrameMailboxSink.hpp src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_frame_mailbox_test.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/game/FrameMailboxSink.cpp -lpthread -o $@

test-ps4-frame-mailbox: $(PS4_FRAME_MAILBOX_TEST)
	./$(PS4_FRAME_MAILBOX_TEST)

$(PS4_FRAME_PLAN_HANDOFF_TEST): tests/ps4_frame_plan_handoff_test.cpp src/platform/ps4/display/ingame/FramePlanHandoff.cpp src/platform/ps4/display/ingame/FramePlanHandoff.hpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/game/FrameMailboxSink.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp src/platform/ps4/transport/RasterFrame.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/overlay/BoxFrame.cpp src/overlay/Color.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_frame_plan_handoff_test.cpp src/platform/ps4/display/ingame/FramePlanHandoff.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/game/FrameMailboxSink.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp $(PS4_RASTER_SOURCES) -lpthread -o $@

test-ps4-frame-plan-handoff: $(PS4_FRAME_PLAN_HANDOFF_TEST)
	./$(PS4_FRAME_PLAN_HANDOFF_TEST)

$(PS4_VIDEOOUT_MANAGER_TEST): tests/ps4_videoout_manager_probe_test.cpp src/platform/ps4/display/VideoOutManagerProbe.cpp src/platform/ps4/display/VideoOutManagerProbe.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_videoout_manager_probe_test.cpp src/platform/ps4/display/VideoOutManagerProbe.cpp -o $@

test-ps4-videoout-manager: $(PS4_VIDEOOUT_MANAGER_TEST)
	./$(PS4_VIDEOOUT_MANAGER_TEST)

$(PS4_VIDEOOUT_HOST_COMMAND_TEST): tests/ps4_videoout_host_command_test.cpp src/platform/ps4/display/VideoOutHostCommand.cpp src/platform/ps4/display/VideoOutHostCommand.hpp src/platform/ps4/display/VideoOutManagerProbe.cpp src/platform/ps4/display/VideoOutManagerProbe.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_videoout_host_command_test.cpp src/platform/ps4/display/VideoOutHostCommand.cpp src/platform/ps4/display/VideoOutManagerProbe.cpp -o $@

test-ps4-videoout-host-command: $(PS4_VIDEOOUT_HOST_COMMAND_TEST)
	./$(PS4_VIDEOOUT_HOST_COMMAND_TEST)

$(PS4_GNM_IMPORT_HOST_COMMAND_TEST): tests/ps4_gnm_import_host_command_test.cpp src/platform/ps4/display/trace/GnmImportHostCommand.cpp src/platform/ps4/display/trace/GnmImportHostCommand.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_gnm_import_host_command_test.cpp src/platform/ps4/display/trace/GnmImportHostCommand.cpp -o $@

test-ps4-gnm-import-host-command: $(PS4_GNM_IMPORT_HOST_COMMAND_TEST)
	./$(PS4_GNM_IMPORT_HOST_COMMAND_TEST)

$(PS4_INGAME_COMPOSITOR_TEST): tests/ps4_ingame_compositor_plan_test.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/CompositorPlan.hpp src/platform/ps4/display/ingame/GnmDescriptors.cpp src/platform/ps4/display/ingame/GnmDescriptors.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_ingame_compositor_plan_test.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp -o $@

test-ps4-ingame: $(PS4_INGAME_COMPOSITOR_TEST)
	./$(PS4_INGAME_COMPOSITOR_TEST)
	python3 tests/ps4_ingame_shader_test.py

$(PS4_GNM_DESCRIPTORS_TEST): tests/ps4_gnm_descriptors_test.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp src/platform/ps4/display/ingame/GnmDescriptors.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_descriptors_test.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp -o $@

test-ps4-gnm-descriptors: $(PS4_GNM_DESCRIPTORS_TEST)
	./$(PS4_GNM_DESCRIPTORS_TEST)

$(PS4_GNM_PM4_TEST): tests/ps4_gnm_pm4_test.cpp src/platform/ps4/display/ingame/GnmPm4.cpp src/platform/ps4/display/ingame/GnmPm4.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_pm4_test.cpp src/platform/ps4/display/ingame/GnmPm4.cpp -o $@

test-ps4-gnm-pm4: $(PS4_GNM_PM4_TEST)
	./$(PS4_GNM_PM4_TEST)

$(PS4_GNM_FLIP_TAIL_TEST): tests/ps4_gnm_flip_tail_test.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmFlipTail.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_flip_tail_test.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp -o $@

test-ps4-gnm-flip-tail: $(PS4_GNM_FLIP_TAIL_TEST)
	./$(PS4_GNM_FLIP_TAIL_TEST)

$(PS4_GNM_TAIL_OBSERVATION_TEST): tests/ps4_gnm_tail_observation_test.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.hpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmFlipTail.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_tail_observation_test.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp -o $@

test-ps4-gnm-tail-observation: $(PS4_GNM_TAIL_OBSERVATION_TEST)
	./$(PS4_GNM_TAIL_OBSERVATION_TEST)

$(PS4_GNM_INTEGRATED_PLAN_TEST): tests/ps4_gnm_integrated_plan_test.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.hpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmFlipTail.hpp src/platform/ps4/display/ingame/GnmDescriptors.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_integrated_plan_test.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp -o $@

test-ps4-gnm-integrated-plan: $(PS4_GNM_INTEGRATED_PLAN_TEST)
	./$(PS4_GNM_INTEGRATED_PLAN_TEST)

$(PS4_GNM_INTEGRATED_PACKET_TEST): tests/ps4_gnm_integrated_packet_test.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.hpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmDescriptors.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_integrated_packet_test.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp -o $@

test-ps4-gnm-integrated-packet: $(PS4_GNM_INTEGRATED_PACKET_TEST)
	./$(PS4_GNM_INTEGRATED_PACKET_TEST)

$(PS4_GNM_INTEGRATED_OVERLAY_TEST): tests/ps4_gnm_integrated_overlay_test.cpp src/platform/ps4/display/ingame/GnmIntegratedOverlay.cpp src/platform/ps4/display/ingame/GnmIntegratedOverlay.hpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmPm4.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_integrated_overlay_test.cpp src/platform/ps4/display/ingame/GnmIntegratedOverlay.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmPm4.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp $(PS4_GNM_TERMINAL_BUILD_SOURCES) -o $@

$(PS4_GNM_INTEGRATED_OVERLAY_TEST): $(PS4_GNM_TERMINAL_BUILD_SOURCES)

test-ps4-gnm-integrated-overlay: $(PS4_GNM_INTEGRATED_OVERLAY_TEST)
	./$(PS4_GNM_INTEGRATED_OVERLAY_TEST)

$(PS4_GNM_FRAME_PRESENTER_TEST): tests/ps4_gnm_frame_presenter_test.cpp src/platform/ps4/game/EarlyColorProbe.cpp src/platform/ps4/display/ingame/GnmFramePresenter.cpp src/platform/ps4/display/ingame/GnmFramePresenter.hpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp src/platform/ps4/display/ingame/GnmIntegratedOverlay.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmPm4.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp src/platform/ps4/display/ingame/FramePlanHandoff.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_frame_presenter_test.cpp src/platform/ps4/game/EarlyColorProbe.cpp src/platform/ps4/display/ingame/GnmFramePresenter.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp src/platform/ps4/display/ingame/GnmIntegratedOverlay.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmPm4.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp src/platform/ps4/display/ingame/FramePlanHandoff.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp $(PS4_GNM_TERMINAL_BUILD_SOURCES) -lpthread -o $@

$(PS4_GNM_FRAME_PRESENTER_TEST): $(PS4_GNM_TERMINAL_BUILD_SOURCES)

test-ps4-gnm-frame-presenter: $(PS4_GNM_FRAME_PRESENTER_TEST)
	./$(PS4_GNM_FRAME_PRESENTER_TEST)

$(PS4_GNM_MEMORY_TEST): tests/ps4_gnm_memory_test.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmMemory.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_memory_test.cpp src/platform/ps4/display/ingame/GnmMemory.cpp -o $@

test-ps4-gnm-memory: $(PS4_GNM_MEMORY_TEST)
	./$(PS4_GNM_MEMORY_TEST)

.PHONY: test-ps4-gnm-publish-policy ps4-gnm-publish-compile
test-ps4: test-ps4-gnm-publish-policy

$(PS4_GNM_PUBLISH_POLICY_TEST): tests/ps4_gnm_publish_policy_test.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.hpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmMemory.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_publish_policy_test.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmMemory.cpp -o $@

test-ps4-gnm-publish-policy: $(PS4_GNM_PUBLISH_POLICY_TEST)
	./$(PS4_GNM_PUBLISH_POLICY_TEST)

.PHONY: test-ps4-gnm-resource-owner ps4-gnm-resource-owner-compile
test-ps4: test-ps4-gnm-resource-owner

$(PS4_GNM_RESOURCE_OWNER_TEST): tests/ps4_gnm_resource_owner_test.cpp src/platform/ps4/display/ingame/GnmResourceOwner.cpp src/platform/ps4/display/ingame/GnmResourceOwner.hpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmMemory.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_resource_owner_test.cpp src/platform/ps4/display/ingame/GnmResourceOwner.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmMemory.cpp -pthread -o $@

test-ps4-gnm-resource-owner: $(PS4_GNM_RESOURCE_OWNER_TEST)
	./$(PS4_GNM_RESOURCE_OWNER_TEST)

ps4-gnm-resource-owner-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/atomic"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmResourceOwner.cpp -o $(PS4_BUILD_DIR)/GnmResourceOwner.cross.o

ps4-gnm-publish-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/orbis/GnmDriver.h"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmMemory.cpp -o $(PS4_BUILD_DIR)/GnmMemory.publish.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmPublishPolicy.cpp -o $(PS4_BUILD_DIR)/GnmPublishPolicy.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmMemory.cpp -o $(PS4_BUILD_DIR)/NativeGnmMemory.publish.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmPublish.cpp -o $(PS4_BUILD_DIR)/NativeGnmPublish.cross.o

$(PS4_GNM_SLOT_RETIREMENT_TEST): tests/ps4_gnm_slot_retirement_test.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_slot_retirement_test.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp -o $@

test-ps4-gnm-slot-retirement: $(PS4_GNM_SLOT_RETIREMENT_TEST)
	./$(PS4_GNM_SLOT_RETIREMENT_TEST)

$(PS4_RELRO_SLOT_HOOK_TEST): tests/ps4_relro_slot_hook_test.cpp src/platform/ps4/display/ingame/RelroSlotHook.cpp src/platform/ps4/display/ingame/RelroSlotHook.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_relro_slot_hook_test.cpp src/platform/ps4/display/ingame/RelroSlotHook.cpp -o $@

test-ps4-relro-slot-hook: $(PS4_RELRO_SLOT_HOOK_TEST)
	./$(PS4_RELRO_SLOT_HOOK_TEST)

$(PS4_PASSIVE_IMPORT_INSPECTION_TEST): tests/ps4_passive_import_inspection_test.cpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp src/platform/ps4/display/ingame/PassiveImportInspection.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_passive_import_inspection_test.cpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp -o $@

test-ps4-passive-import-inspection: $(PS4_PASSIVE_IMPORT_INSPECTION_TEST)
	./$(PS4_PASSIVE_IMPORT_INSPECTION_TEST)

$(PS4_NATIVE_PASSIVE_IMPORT_INSPECTION_TEST): tests/ps4_native_passive_import_inspection_test.cpp tests/ps4_native_import_fakes/GoldHEN.h tests/ps4_native_import_fakes/orbis/libkernel.h tests/ps4_native_import_fakes/orbis/GnmDriver.h tests/ps4_native_import_fakes/orbis/VideoOut.h src/platform/ps4/display/ingame/NativePassiveImportInspection.cpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp src/platform/ps4/game/TargetGuard.cpp src/platform/ps4/game/ExecutableGuardCadence.cpp src/platform/ps4/memory/NativeKernelRead.cpp src/platform/ps4/memory/NativeProcessMemory.cpp src/platform/ps4/WorldProbe.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_import_fakes $(CPPFLAGS) $(CXXFLAGS) tests/ps4_native_passive_import_inspection_test.cpp src/platform/ps4/display/ingame/NativePassiveImportInspection.cpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp src/platform/ps4/game/TargetGuard.cpp src/platform/ps4/game/ExecutableGuardCadence.cpp src/platform/ps4/memory/NativeKernelRead.cpp src/platform/ps4/memory/NativeProcessMemory.cpp src/platform/ps4/WorldProbe.cpp -o $@

test-ps4-native-passive-import-inspection: $(PS4_NATIVE_PASSIVE_IMPORT_INSPECTION_TEST)
	./$(PS4_NATIVE_PASSIVE_IMPORT_INSPECTION_TEST)

ps4-passive-import-inspection-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/PassiveImportInspection.cpp -o $(PS4_BUILD_DIR)/PassiveImportInspection.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativePassiveImportInspection.cpp -o $(PS4_BUILD_DIR)/NativePassiveImportInspection.cross.o

PS4_SHARED_UI_SOURCES := src/ui/ControlMenu.cpp src/ui/ColorPicker.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/ui/ItemIconCatalog.cpp src/ui/ItemOverlay.cpp src/app/MenuSettings.cpp src/app/MenuSettingsDefaults.cpp src/platform/ps4/ConfigPath.cpp src/input/AimKey.cpp src/aim/AimFov.cpp src/items/AmmoPickup.cpp src/items/ItemRarityFilter.cpp src/items/ItemBlacklist.cpp src/items/ItemKeywordWhitelist.cpp src/overlay/Color.cpp src/world/VehicleTypes.cpp
PS4_RASTER_SOURCES := src/platform/ps4/transport/RasterFrame.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/overlay/BoxFrame.cpp src/overlay/Color.cpp

$(PS4_HOST_RUNNER): src/platform/ps4/HostRunner.cpp src/platform/ps4/DebugTransport.cpp src/platform/ps4/Ps4ProcessMemory.cpp src/platform/ps4/ReadPlan.cpp src/platform/ps4/WorldProbe.cpp src/platform/ps4/PlayerProbe.cpp src/platform/ps4/PlayerContextProbe.cpp src/platform/ps4/MeshBoundsProbe.cpp src/platform/ps4/CameraProbe.cpp src/platform/ps4/PlayerPreview.cpp src/platform/ps4/PickupProbe.cpp src/platform/ps4/PickupPreview.cpp src/platform/ps4/ActorProbe.cpp src/platform/ps4/ActorPreview.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp src/platform/ps4/ipc/Stream.cpp src/platform/ps4/transport/RasterFrame.cpp src/chests/ChestClassIdentity.cpp src/items/ItemTracerProjection.cpp src/overlay/BoxFrame.cpp src/overlay/Projection.cpp $(PS4_SHARED_UI_SOURCES) src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 src/platform/ps4/HostRunner.cpp src/platform/ps4/DebugTransport.cpp src/platform/ps4/Ps4ProcessMemory.cpp src/platform/ps4/ReadPlan.cpp src/platform/ps4/WorldProbe.cpp src/platform/ps4/PlayerProbe.cpp src/platform/ps4/PlayerContextProbe.cpp src/platform/ps4/MeshBoundsProbe.cpp src/platform/ps4/CameraProbe.cpp src/platform/ps4/PlayerPreview.cpp src/platform/ps4/PickupProbe.cpp src/platform/ps4/PickupPreview.cpp src/platform/ps4/ActorProbe.cpp src/platform/ps4/ActorPreview.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp src/platform/ps4/ipc/Stream.cpp src/platform/ps4/transport/RasterFrame.cpp src/chests/ChestClassIdentity.cpp src/items/ItemTracerProjection.cpp src/overlay/BoxFrame.cpp src/overlay/Projection.cpp $(PS4_SHARED_UI_SOURCES) $(BUILD_DIR)/math/Finite.o -lpthread -o $@

$(PS4_HOST_PROBE): src/platform/ps4/HostProbe.cpp src/platform/ps4/DebugTransport.cpp src/platform/ps4/DebugTransport.hpp src/platform/ps4/Ps4ProcessMemory.cpp src/platform/ps4/Ps4ProcessMemory.hpp src/platform/ps4/ReadPlan.cpp src/platform/ps4/display/VideoOutHostCommand.cpp src/platform/ps4/display/VideoOutManagerProbe.cpp src/platform/ps4/display/trace/GnmImportHostCommand.cpp src/platform/ps4/display/trace/GnmImportHostCommand.hpp src/memory/ProcessMemory.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 src/platform/ps4/HostProbe.cpp src/platform/ps4/DebugTransport.cpp src/platform/ps4/Ps4ProcessMemory.cpp src/platform/ps4/ReadPlan.cpp src/platform/ps4/display/VideoOutHostCommand.cpp src/platform/ps4/display/VideoOutManagerProbe.cpp src/platform/ps4/display/trace/GnmImportHostCommand.cpp -lpthread -o $@

$(PS4_READ_PLAN_TEST): tests/ps4_read_plan_test.cpp src/platform/ps4/ReadPlan.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_read_plan_test.cpp src/platform/ps4/ReadPlan.cpp -o $@

test-ps4-reads: $(PS4_READ_PLAN_TEST)
	./$(PS4_READ_PLAN_TEST)

$(PS4_WORLD_PROBE_TEST): tests/ps4_world_probe_test.cpp src/platform/ps4/WorldProbe.cpp src/platform/ps4/WorldProbe.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_world_probe_test.cpp src/platform/ps4/WorldProbe.cpp -o $@

test-ps4-world: $(PS4_WORLD_PROBE_TEST)
	./$(PS4_WORLD_PROBE_TEST)

ps4-prx-link-probe: src/platform/ps4/display/build-prx-link-probe.sh src/platform/ps4/display/PrxLinkProbe.c
	OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/display/build-prx-link-probe.sh

ps4-native-menu-probe: src/platform/ps4/display/build-menu-link-probe.sh src/platform/ps4/display/MenuLinkProbe.cpp
	OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/display/build-menu-link-probe.sh

ps4-menu-link-probe: ps4-native-menu-probe

ps4-videoout-trace: src/platform/ps4/display/trace/build.sh src/platform/ps4/display/trace/HookSafety.c src/platform/ps4/display/trace/HookSafety.h src/platform/ps4/display/trace/TraceLog.c src/platform/ps4/display/trace/TraceLog.h src/platform/ps4/display/trace/VideoOutTrace.c
	OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/display/trace/build.sh

ps4-videoout-resolve: src/platform/ps4/display/trace/build-resolve.sh src/platform/ps4/display/trace/HookSafety.c src/platform/ps4/display/trace/HookSafety.h src/platform/ps4/display/trace/ResolveProbe.c
	OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/display/trace/build-resolve.sh

ps4-shellui-probe: src/platform/ps4/display/shell/build.sh src/platform/ps4/display/shell/Entry.c src/platform/ps4/display/shell/ShellSingleton.c src/platform/ps4/display/shell/ShellSingleton.h src/platform/ps4/display/shell/ShellWidget.c src/platform/ps4/display/shell/ShellWidget.h src/platform/ps4/display/shell/MonoTypes.h src/platform/ps4/display/shell/PuiInventory.c src/platform/ps4/display/shell/PuiInventory.h src/platform/ps4/display/shell/PuiBitmap.c src/platform/ps4/display/shell/PuiBitmap.h src/platform/ps4/display/shell/ShellTarget.c src/platform/ps4/display/shell/ShellTarget.h src/platform/ps4/display/shell/ShellLog.c src/platform/ps4/display/shell/ShellLog.h src/platform/ps4/display/shell/FrameRead.c src/platform/ps4/display/shell/FrameRead.h src/platform/ps4/display/shell/FrameEventMailbox.c src/platform/ps4/display/shell/FrameEventMailbox.h src/platform/ps4/display/shell/FrameReceiver.c src/platform/ps4/display/shell/FrameReceiver.h src/platform/ps4/display/shell/ShellUpdateHook.c src/platform/ps4/display/shell/ShellUpdateHook.h src/platform/ps4/transport/RasterWire.h
	OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/display/shell/build.sh

ps4-shell-menu:
	WINSHIPPING_SHELL_MENU_MODE=1 OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/display/shell/build.sh

ps4-shellui-trigger: src/platform/ps4/display/shell/trigger/build.sh src/platform/ps4/display/shell/trigger/Trigger.c
	PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)/libPS4" WINSHIPPING_EXPECTED_SHELL_PID="$(WINSHIPPING_EXPECTED_SHELL_PID)" src/platform/ps4/display/shell/trigger/build.sh

.PHONY: ps4-production ps4-shell-producer ps4-inert test-ps4-production-startup-policy
ps4-production: src/platform/ps4/game/build.sh src/platform/ps4/game/EntryProduction.cpp src/platform/ps4/game/ingame-link-sources.sh src/platform/ps4/game/verify-production-startup.py
	PS4_PRODUCTION=1 OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/game/build.sh

ps4-shell-producer: src/platform/ps4/game/build.sh src/platform/ps4/game/EntryShellProducer.cpp src/platform/ps4/game/verify-shell-producer.py
	PS4_PRODUCTION=1 PS4_SHELL_PRODUCER=1 OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/game/build.sh

ps4-inert ps4-native-snapshot-probe: src/platform/ps4/game/build.sh src/platform/ps4/game/EntryInert.cpp src/platform/ps4/game/ingame-link-sources.sh src/platform/ps4/game/verify-inert-startup.py
	PS4_PRODUCTION=0 OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/game/build.sh

$(PS4_BUILD_DIR)/ps4-production-startup-policy-test: tests/ps4_production_startup_policy_test.cpp src/platform/ps4/game/ProductionStartupPolicy.cpp src/platform/ps4/game/ProductionStartupPolicy.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_production_startup_policy_test.cpp src/platform/ps4/game/ProductionStartupPolicy.cpp -o $@

test-ps4-production-startup-policy: $(PS4_BUILD_DIR)/ps4-production-startup-policy-test
	./$(PS4_BUILD_DIR)/ps4-production-startup-policy-test

test-ps4: test-ps4-production-startup-policy

.PHONY: ps4-early-pixel-test
ps4-early-pixel-test:
	PS4_EARLY_PIXEL=1 OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/game/build.sh

.PHONY: ps4-early-menu-test
ps4-early-menu-test: test-ps4-early-menu-frame
	PS4_EARLY_PIXEL=1 PS4_EARLY_NEO_OBSERVED=1 PS4_EARLY_NEO_BURST=1 PS4_EARLY_NEO_MENU=1 OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" src/platform/ps4/game/build.sh

.PHONY: test-ps4-build-startup-invariant
test-ps4-build-startup-invariant:
	python3 tests/ps4_build_startup_invariant_test.py

$(PS4_PAD_INPUT_TEST): tests/ps4_pad_input_test.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/input/PadInput.hpp src/platform/InputState.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_pad_input_test.cpp src/platform/ps4/input/PadInput.cpp -o $@

test-ps4-pad: $(PS4_PAD_INPUT_TEST)
	./$(PS4_PAD_INPUT_TEST)

$(PS4_MENU_SESSION_TEST): tests/ps4_menu_session_test.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/input/PadSampleContinuity.cpp $(PS4_SHARED_UI_SOURCES) $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_menu_session_test.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/input/PadSampleContinuity.cpp $(PS4_SHARED_UI_SOURCES) $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-menu: $(PS4_MENU_SESSION_TEST)
	./$(PS4_MENU_SESSION_TEST)

$(PS4_NATIVE_MEMORY_TEST): tests/ps4_native_process_memory_test.cpp src/platform/ps4/memory/NativeProcessMemory.cpp src/platform/ps4/memory/NativeProcessMemory.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_native_process_memory_test.cpp src/platform/ps4/memory/NativeProcessMemory.cpp -o $@

test-ps4-native-memory: $(PS4_NATIVE_MEMORY_TEST)
	./$(PS4_NATIVE_MEMORY_TEST)

$(PS4_PS4DEBUG_MEMORY_TEST): tests/ps4_ps4debug_process_memory_test.cpp src/platform/ps4/memory/Ps4debugProcessMemory.cpp src/platform/ps4/memory/Ps4debugProcessMemory.hpp src/platform/ps4/ReadPlan.cpp src/platform/ps4/ReadPlan.hpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_ps4debug_process_memory_test.cpp src/platform/ps4/memory/Ps4debugProcessMemory.cpp src/platform/ps4/ReadPlan.cpp -o $@

test-ps4-ps4debug-memory: $(PS4_PS4DEBUG_MEMORY_TEST)
	./$(PS4_PS4DEBUG_MEMORY_TEST)

$(PS4_PLAYER_PROBE_TEST): tests/ps4_player_probe_test.cpp src/platform/ps4/PlayerProbe.cpp src/platform/ps4/PlayerProbe.hpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_player_probe_test.cpp src/platform/ps4/PlayerProbe.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-players: $(PS4_PLAYER_PROBE_TEST)
	./$(PS4_PLAYER_PROBE_TEST)

$(PS4_PLAYER_CONTEXT_TEST): tests/ps4_player_context_probe_test.cpp src/platform/ps4/PlayerContextProbe.cpp src/platform/ps4/PlayerContextProbe.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_player_context_probe_test.cpp src/platform/ps4/PlayerContextProbe.cpp -o $@

test-ps4-context: $(PS4_PLAYER_CONTEXT_TEST)
	./$(PS4_PLAYER_CONTEXT_TEST)

$(PS4_MESH_BOUNDS_TEST): tests/ps4_mesh_bounds_probe_test.cpp src/platform/ps4/MeshBoundsProbe.cpp src/platform/ps4/MeshBoundsProbe.hpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_mesh_bounds_probe_test.cpp src/platform/ps4/MeshBoundsProbe.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-mesh-bounds: $(PS4_MESH_BOUNDS_TEST)
	./$(PS4_MESH_BOUNDS_TEST)

$(PS4_PLAYER_PREVIEW_TEST): tests/ps4_player_preview_test.cpp src/platform/ps4/CameraProbe.cpp src/platform/ps4/PlayerPreview.cpp src/overlay/Projection.cpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_player_preview_test.cpp src/platform/ps4/CameraProbe.cpp src/platform/ps4/PlayerPreview.cpp src/overlay/Projection.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-preview: $(PS4_PLAYER_PREVIEW_TEST)
	./$(PS4_PLAYER_PREVIEW_TEST)

$(PS4_PICKUP_PROBE_TEST): tests/ps4_pickup_probe_test.cpp src/platform/ps4/PickupProbe.cpp src/platform/ps4/PickupProbe.hpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_pickup_probe_test.cpp src/platform/ps4/PickupProbe.cpp $(BUILD_DIR)/math/Finite.o -o $@

$(PS4_PICKUP_PREVIEW_TEST): tests/ps4_pickup_preview_test.cpp src/platform/ps4/PickupPreview.cpp src/items/ItemTracerProjection.cpp src/items/ItemKeywordWhitelist.cpp src/overlay/Projection.cpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_pickup_preview_test.cpp src/platform/ps4/PickupPreview.cpp src/items/ItemTracerProjection.cpp src/items/ItemKeywordWhitelist.cpp src/overlay/Projection.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-pickups: $(PS4_PICKUP_PROBE_TEST) $(PS4_PICKUP_PREVIEW_TEST)
	./$(PS4_PICKUP_PROBE_TEST)
	./$(PS4_PICKUP_PREVIEW_TEST)

$(PS4_ACTOR_PROBE_TEST): tests/ps4_actor_probe_test.cpp src/platform/ps4/ActorProbe.cpp src/platform/ps4/ActorProbe.hpp src/chests/ChestClassIdentity.cpp src/world/VehicleTypes.cpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_actor_probe_test.cpp src/platform/ps4/ActorProbe.cpp src/chests/ChestClassIdentity.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o -o $@

$(PS4_ACTOR_PREVIEW_TEST): tests/ps4_actor_preview_test.cpp src/platform/ps4/ActorPreview.cpp src/platform/ps4/ActorPreview.hpp src/overlay/Projection.cpp src/platform/ps4/Offsets.hpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_actor_preview_test.cpp src/platform/ps4/ActorPreview.cpp src/overlay/Projection.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-actors: $(PS4_ACTOR_PROBE_TEST) $(PS4_ACTOR_PREVIEW_TEST)
	./$(PS4_ACTOR_PROBE_TEST)
	./$(PS4_ACTOR_PREVIEW_TEST)

$(PS4_ACTOR_MARKERS_TEST): tests/ps4_actor_markers_test.cpp src/platform/ps4/game/ActorMarkers.cpp src/platform/ps4/game/ActorMarkers.hpp src/chests/ChestCard.cpp src/chests/ChestCard.hpp src/ui/WorldObjectOverlay.cpp $(PS4_SHARED_UI_SOURCES) $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_actor_markers_test.cpp src/platform/ps4/game/ActorMarkers.cpp src/chests/ChestCard.cpp src/ui/WorldObjectOverlay.cpp $(PS4_SHARED_UI_SOURCES) $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-actor-markers: $(PS4_ACTOR_MARKERS_TEST)
	./$(PS4_ACTOR_MARKERS_TEST)

$(PS4_FRAME_TRANSPORT_TEST): tests/ps4_frame_transport_test.cpp src/platform/ps4/transport/Frame.cpp src/platform/ps4/transport/Frame.hpp src/platform/ps4/transport/Wire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_frame_transport_test.cpp src/platform/ps4/transport/Frame.cpp -o $@

$(PS4_FRAME_WIRE_C_TEST): tests/ps4_frame_wire_c_test.c src/platform/ps4/transport/Wire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Werror -DWINSHIPPING_PS4=1 tests/ps4_frame_wire_c_test.c -o $@

test-ps4-frame-transport: $(PS4_FRAME_TRANSPORT_TEST) $(PS4_FRAME_WIRE_C_TEST)
	./$(PS4_FRAME_TRANSPORT_TEST)
	./$(PS4_FRAME_WIRE_C_TEST)

$(PS4_PAD_READ_TEST): tests/ps4_pad_read_test.cpp src/platform/ps4/input/PadRead.cpp src/platform/ps4/input/PadRead.hpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/input/PadInput.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_pad_read_test.cpp src/platform/ps4/input/PadRead.cpp src/platform/ps4/input/PadInput.cpp -o $@

test-ps4-pad-read: $(PS4_PAD_READ_TEST)
	./$(PS4_PAD_READ_TEST)

$(PS4_RASTER_FRAME_TEST): tests/ps4_raster_frame_test.cpp $(PS4_RASTER_SOURCES) src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_raster_frame_test.cpp $(PS4_RASTER_SOURCES) -o $@

$(PS4_RASTER_WIRE_C_TEST): tests/ps4_raster_wire_c_test.c src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Werror -DWINSHIPPING_PS4=1 tests/ps4_raster_wire_c_test.c -o $@

test-ps4-raster-frame: $(PS4_RASTER_FRAME_TEST) $(PS4_RASTER_WIRE_C_TEST)
	./$(PS4_RASTER_FRAME_TEST)
	./$(PS4_RASTER_WIRE_C_TEST)

$(PS4_SHELL_FRAME_READ_TEST): tests/ps4_shell_frame_read_test.c src/platform/ps4/display/shell/FrameRead.c src/platform/ps4/display/shell/FrameRead.h src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Werror -DWINSHIPPING_PS4=1 tests/ps4_shell_frame_read_test.c src/platform/ps4/display/shell/FrameRead.c -o $@

test-ps4-shell-frame-read: $(PS4_SHELL_FRAME_READ_TEST)
	./$(PS4_SHELL_FRAME_READ_TEST)

$(PS4_SHELL_LOG_TEST): tests/ps4_shell_log_test.c tests/fakes/orbis/libkernel.h src/platform/ps4/display/shell/ShellLog.c src/platform/ps4/display/shell/ShellLog.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) -Itests/fakes -std=c11 -Wall -Wextra -Werror tests/ps4_shell_log_test.c src/platform/ps4/display/shell/ShellLog.c -o $@

test-ps4-shell-log: $(PS4_SHELL_LOG_TEST)
	./$(PS4_SHELL_LOG_TEST)

$(PS4_SCENE_COMPOSER_TEST): tests/ps4_scene_composer_test.cpp src/platform/ps4/game/SceneComposer.cpp $(PS4_RASTER_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_scene_composer_test.cpp src/platform/ps4/game/SceneComposer.cpp $(PS4_RASTER_SOURCES) -o $@

test-ps4-scene-composer: $(PS4_SCENE_COMPOSER_TEST)
	./$(PS4_SCENE_COMPOSER_TEST)

$(PS4_IPC_STREAM_TEST): tests/ps4_ipc_stream_test.cpp src/platform/ps4/ipc/Stream.cpp $(PS4_RASTER_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_ipc_stream_test.cpp src/platform/ps4/ipc/Stream.cpp $(PS4_RASTER_SOURCES) -o $@

test-ps4-ipc-stream: $(PS4_IPC_STREAM_TEST)
	./$(PS4_IPC_STREAM_TEST)

$(PS4_LOOPBACK_FRAME_SINK_TEST): tests/ps4_loopback_frame_sink_test.cpp src/platform/ps4/game/LoopbackFrameSink.cpp src/platform/ps4/game/LoopbackFrameSink.hpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/ipc/Stream.cpp src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_loopback_frame_sink_test.cpp src/platform/ps4/game/LoopbackFrameSink.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/ipc/Stream.cpp -o $@

test-ps4-loopback-frame-sink: $(PS4_LOOPBACK_FRAME_SINK_TEST)
	./$(PS4_LOOPBACK_FRAME_SINK_TEST)

$(PS4_LATEST_FRAME_MAILBOX_TEST): tests/ps4_latest_frame_mailbox_test.cpp src/platform/ps4/game/LatestFrameMailbox.cpp src/platform/ps4/game/LatestFrameMailbox.hpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread -DWINSHIPPING_PS4=1 tests/ps4_latest_frame_mailbox_test.cpp src/platform/ps4/game/LatestFrameMailbox.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp -o $@

test-ps4-latest-frame-mailbox: $(PS4_LATEST_FRAME_MAILBOX_TEST)
	./$(PS4_LATEST_FRAME_MAILBOX_TEST)

$(PS4_RUNTIME_THREAD_OWNERSHIP_TEST): tests/ps4_runtime_thread_ownership_test.cpp src/platform/ps4/game/RuntimeThreadOwnership.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_runtime_thread_ownership_test.cpp -o $@

test-ps4-runtime-thread-ownership: $(PS4_RUNTIME_THREAD_OWNERSHIP_TEST)
	./$(PS4_RUNTIME_THREAD_OWNERSHIP_TEST)

$(PS4_SHELL_SINGLETON_TEST): tests/ps4_shell_singleton_test.c tests/shell_loader_fakes/orbis/libkernel.h src/platform/ps4/display/shell/ShellSingleton.c src/platform/ps4/display/shell/ShellSingleton.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) -Itests/shell_loader_fakes -std=c11 -Wall -Wextra -Werror tests/ps4_shell_singleton_test.c src/platform/ps4/display/shell/ShellSingleton.c -o $@

test-ps4-shell-singleton: $(PS4_SHELL_SINGLETON_TEST)
	./$(PS4_SHELL_SINGLETON_TEST)

$(PS4_SHELL_ENTRY_TEST): tests/ps4_shell_entry_test.c tests/shell_loader_fakes/orbis/libkernel.h src/platform/ps4/display/shell/Entry.c src/platform/ps4/display/shell/ShellWidget.h src/platform/ps4/display/shell/ShellTarget.h src/platform/ps4/display/shell/PuiBitmap.h src/platform/ps4/display/shell/FrameReceiver.h src/platform/ps4/display/shell/ShellSingleton.h src/platform/ps4/display/shell/ShellUpdateHook.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CC) $(CPPFLAGS) -Itests/shell_loader_fakes -std=c11 -Wall -Wextra -Werror tests/ps4_shell_entry_test.c src/platform/ps4/display/shell/Entry.c -o $@

test-ps4-shell-entry: $(PS4_SHELL_ENTRY_TEST)
	./$(PS4_SHELL_ENTRY_TEST)

$(PS4_SHELL_LOADER_POLICY_TEST): tests/ps4_shell_loader_policy_test.cpp src/platform/ps4/display/loader/ShellLoaderPolicy.cpp src/platform/ps4/display/loader/ShellLoaderPolicy.hpp src/platform/ps4/Offsets.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_shell_loader_policy_test.cpp src/platform/ps4/display/loader/ShellLoaderPolicy.cpp -o $@

test-ps4-shell-loader-policy: $(PS4_SHELL_LOADER_POLICY_TEST)
	./$(PS4_SHELL_LOADER_POLICY_TEST)

$(PS4_OVERLAY_BACKEND_TEST): tests/ps4_overlay_backend_test.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp $(PS4_RASTER_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_overlay_backend_test.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp $(PS4_RASTER_SOURCES) -o $@

test-ps4-overlay-backend: $(PS4_OVERLAY_BACKEND_TEST)
	./$(PS4_OVERLAY_BACKEND_TEST)

$(PS4_RUNTIME_SESSION_TEST): tests/ps4_runtime_session_test.cpp src/platform/ps4/game/RuntimeFovCircle.cpp src/platform/ps4/game/RuntimeSession.cpp src/platform/ps4/game/FrameMailboxSink.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp $(PS4_RASTER_SOURCES) $(PS4_SHARED_UI_SOURCES) $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_session_test.cpp src/platform/ps4/game/RuntimeFovCircle.cpp src/platform/ps4/game/RuntimeSession.cpp src/platform/ps4/game/FrameMailboxSink.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/display/Ps4OverlayBackend.cpp $(PS4_RASTER_SOURCES) $(filter-out src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp src/overlay/Color.cpp,$(PS4_SHARED_UI_SOURCES)) $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-runtime-session: $(PS4_RUNTIME_SESSION_TEST)
	./$(PS4_RUNTIME_SESSION_TEST)

$(PS4_RUNTIME_CAPTURE_TEST): tests/ps4_runtime_capture_test.cpp src/platform/ps4/game/RuntimeCapture.cpp src/platform/ps4/game/RuntimeCapture.hpp src/platform/ps4/game/RuntimePickupCache.cpp src/platform/ps4/game/RuntimeActorCache.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/game/PlayerBoxSelection.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_capture_test.cpp src/platform/ps4/game/RuntimeCapture.cpp src/platform/ps4/game/RuntimePickupCache.cpp src/platform/ps4/game/RuntimeActorCache.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/game/PlayerBoxSelection.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp -o $@

test-ps4-runtime-capture: $(PS4_RUNTIME_CAPTURE_TEST)
	./$(PS4_RUNTIME_CAPTURE_TEST)

$(PS4_RUNTIME_ACTOR_MARKERS_TEST): tests/ps4_runtime_actor_markers_test.cpp src/platform/ps4/game/RuntimeActorMarkers.cpp src/platform/ps4/game/RuntimeActorCache.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_actor_markers_test.cpp src/platform/ps4/game/RuntimeActorMarkers.cpp src/platform/ps4/game/RuntimeActorCache.cpp src/ui/UiDrawList.cpp src/ui/BitmapFont.cpp -o $@

test-ps4-runtime-actor-markers: $(PS4_RUNTIME_ACTOR_MARKERS_TEST)
	./$(PS4_RUNTIME_ACTOR_MARKERS_TEST)

$(PS4_RUNTIME_PRESENTER_REGISTRATION_TEST): tests/ps4_runtime_presenter_registration_test.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp src/platform/ps4/game/RuntimePresenterRegistration.hpp src/platform/ps4/transport/RasterWire.h | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_presenter_registration_test.cpp src/platform/ps4/game/RuntimePresenterRegistration.cpp -o $@

test-ps4-runtime-presenter-registration: $(PS4_RUNTIME_PRESENTER_REGISTRATION_TEST)
	./$(PS4_RUNTIME_PRESENTER_REGISTRATION_TEST)

$(PS4_RUNTIME_ITEMS_TEST): tests/ps4_runtime_items_test.cpp src/platform/ps4/game/RuntimeItems.cpp src/items/AmmoPickup.cpp src/items/ItemBlacklist.cpp src/items/ItemKeywordWhitelist.cpp src/items/ItemRarityFilter.cpp src/app/MenuSettings.cpp src/app/MenuSettingsDefaults.cpp src/platform/ps4/ConfigPath.cpp src/input/AimKey.cpp src/aim/AimFov.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_items_test.cpp src/platform/ps4/game/RuntimeItems.cpp src/items/AmmoPickup.cpp src/items/ItemBlacklist.cpp src/items/ItemKeywordWhitelist.cpp src/items/ItemRarityFilter.cpp src/app/MenuSettings.cpp src/app/MenuSettingsDefaults.cpp src/platform/ps4/ConfigPath.cpp src/input/AimKey.cpp src/aim/AimFov.cpp src/world/VehicleTypes.cpp $(BUILD_DIR)/math/Finite.o -o $@

test-ps4-runtime-items: $(PS4_RUNTIME_ITEMS_TEST)
	./$(PS4_RUNTIME_ITEMS_TEST)

$(PS4_PLAYER_BOX_SELECTION_TEST): tests/ps4_player_box_selection_test.cpp src/platform/ps4/game/PlayerBoxSelection.cpp src/platform/ps4/game/PlayerBoxSelection.hpp src/platform/ps4/PlayerPreview.hpp src/platform/ps4/PlayerProbe.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_player_box_selection_test.cpp src/platform/ps4/game/PlayerBoxSelection.cpp -o $@

test-ps4-player-box-selection: $(PS4_PLAYER_BOX_SELECTION_TEST)
	./$(PS4_PLAYER_BOX_SELECTION_TEST)

$(PS4_RUNTIME_PICKUP_CACHE_TEST): tests/ps4_runtime_pickup_cache_test.cpp src/platform/ps4/game/RuntimePickupCache.cpp src/platform/ps4/game/RuntimePickupCache.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_pickup_cache_test.cpp src/platform/ps4/game/RuntimePickupCache.cpp -o $@

test-ps4-runtime-pickup-cache: $(PS4_RUNTIME_PICKUP_CACHE_TEST)
	./$(PS4_RUNTIME_PICKUP_CACHE_TEST)

$(PS4_RUNTIME_FRAME_SCHEDULE_TEST): tests/ps4_runtime_frame_schedule_test.cpp src/platform/ps4/game/RuntimeFrameSchedule.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_runtime_frame_schedule_test.cpp -o $@

test-ps4-runtime-frame-schedule: $(PS4_RUNTIME_FRAME_SCHEDULE_TEST)
	./$(PS4_RUNTIME_FRAME_SCHEDULE_TEST)

ps4-payload-smoke: $(PS4_PAYLOAD_SMOKE)

$(PS4_PAYLOAD_SMOKE): src/platform/ps4/PayloadEntry.S $(PS4_PAYLOAD_LINKER) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(PS4_AS) --64 -o $(PS4_BUILD_DIR)/PayloadEntry.o src/platform/ps4/PayloadEntry.S
	$(PS4_LD) -pie --no-dynamic-linker -e _start -T $(PS4_PAYLOAD_LINKER) -o $@ $(PS4_BUILD_DIR)/PayloadEntry.o

PS4_VIDEOOUT_REGISTRATION_TRACKER_TEST := $(PS4_BUILD_DIR)/ps4-videoout-registration-tracker-test
.PHONY: test-ps4-videoout-registration-tracker
test-ps4: test-ps4-videoout-registration-tracker

$(PS4_VIDEOOUT_REGISTRATION_TRACKER_TEST): tests/ps4_videoout_registration_tracker_test.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp src/platform/ps4/display/ingame/CompositorPlan.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_videoout_registration_tracker_test.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp -pthread -o $@

test-ps4-videoout-registration-tracker: $(PS4_VIDEOOUT_REGISTRATION_TRACKER_TEST)
	./$(PS4_VIDEOOUT_REGISTRATION_TRACKER_TEST)

PS4_NATIVE_GNM_MEMORY_TEST := $(PS4_BUILD_DIR)/ps4-native-gnm-memory-test
.PHONY: test-ps4-native-gnm-memory
test-ps4: test-ps4-native-gnm-memory

$(PS4_NATIVE_GNM_MEMORY_TEST): tests/ps4_native_gnm_memory_test.cpp tests/ps4_native_gnm_fakes/orbis/libkernel.h src/platform/ps4/display/ingame/NativeGnmMemory.cpp src/platform/ps4/display/ingame/NativeGnmMemory.hpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmMemory.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_gnm_fakes $(CPPFLAGS) $(CXXFLAGS) tests/ps4_native_gnm_memory_test.cpp src/platform/ps4/display/ingame/NativeGnmMemory.cpp src/platform/ps4/display/ingame/GnmMemory.cpp -o $@

test-ps4-native-gnm-memory: $(PS4_NATIVE_GNM_MEMORY_TEST)
	./$(PS4_NATIVE_GNM_MEMORY_TEST)

PS4_GNM_SUBMIT_ADAPTER_SOURCES := src/platform/ps4/display/ingame/GnmSubmitAdapter.cpp src/platform/ps4/display/ingame/GnmResourceOwner.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/GnmFramePresenter.cpp src/platform/ps4/display/ingame/GnmIntegratedOverlay.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmPm4.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp src/platform/ps4/display/ingame/FramePlanHandoff.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/display/ingame/CompositorPlan.cpp src/platform/ps4/display/ingame/GnmDescriptors.cpp
PS4_GNM_SUBMIT_ADAPTER_SOURCES += $(PS4_GNM_TERMINAL_BUILD_SOURCES)
PS4_GNM_SUBMIT_ADAPTER_TEST := $(PS4_BUILD_DIR)/ps4-gnm-submit-adapter-test
.PHONY: test-ps4-gnm-submit-adapter ps4-gnm-submit-adapter-compile
test-ps4: test-ps4-gnm-submit-adapter

$(PS4_GNM_SUBMIT_ADAPTER_TEST): tests/ps4_gnm_submit_adapter_test.cpp src/platform/ps4/display/ingame/GnmSubmitAdapter.hpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_submit_adapter_test.cpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) -pthread -o $@

test-ps4-gnm-submit-adapter: $(PS4_GNM_SUBMIT_ADAPTER_TEST)
	./$(PS4_GNM_SUBMIT_ADAPTER_TEST)

ps4-gnm-submit-adapter-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/atomic"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmSubmitAdapter.cpp -o $(PS4_BUILD_DIR)/GnmSubmitAdapter.cross.o

PS4_VIDEOOUT_SURFACE_TEST := $(PS4_BUILD_DIR)/ps4-videoout-surface-verifier-test
.PHONY: test-ps4-videoout-surface-verifier ps4-videoout-surface-compile
test-ps4: test-ps4-videoout-surface-verifier

$(PS4_VIDEOOUT_SURFACE_TEST): tests/ps4_videoout_surface_verifier_test.cpp tests/ps4_native_gnm_fakes/orbis/libkernel.h src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp src/platform/ps4/display/ingame/NativeVideoOutSurfaceProtection.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_gnm_fakes $(CPPFLAGS) $(CXXFLAGS) tests/ps4_videoout_surface_verifier_test.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp src/platform/ps4/display/ingame/NativeVideoOutSurfaceProtection.cpp -o $@

test-ps4-videoout-surface-verifier: $(PS4_VIDEOOUT_SURFACE_TEST)
	./$(PS4_VIDEOOUT_SURFACE_TEST)

ps4-videoout-surface-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/orbis/libkernel.h"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp -o $(PS4_BUILD_DIR)/VideoOutSurfaceVerifier.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeVideoOutSurfaceProtection.cpp -o $(PS4_BUILD_DIR)/NativeVideoOutSurfaceProtection.cross.o

PS4_NATIVE_GNM_SUBMIT_READS_TEST := $(PS4_BUILD_DIR)/ps4-native-gnm-submit-reads-test
.PHONY: test-ps4-native-gnm-submit-reads ps4-native-gnm-submit-reads-compile
test-ps4: test-ps4-native-gnm-submit-reads

$(PS4_NATIVE_GNM_SUBMIT_READS_TEST): tests/ps4_native_gnm_submit_reads_test.cpp tests/ps4_native_gnm_fakes/orbis/libkernel.h src/platform/ps4/display/ingame/NativeGnmSubmitReads.cpp src/platform/ps4/display/ingame/NativeGnmSubmitReads.hpp src/platform/ps4/memory/NativeKernelRead.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_gnm_fakes $(CPPFLAGS) $(CXXFLAGS) tests/ps4_native_gnm_submit_reads_test.cpp src/platform/ps4/display/ingame/NativeGnmSubmitReads.cpp -o $@

test-ps4-native-gnm-submit-reads: $(PS4_NATIVE_GNM_SUBMIT_READS_TEST)
	./$(PS4_NATIVE_GNM_SUBMIT_READS_TEST)

ps4-native-gnm-submit-reads-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/orbis/libkernel.h"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmSubmitReads.cpp -o $(PS4_BUILD_DIR)/NativeGnmSubmitReads.cross.o

PS4_GNM_COMPLETION_SAMPLER_TEST := $(PS4_BUILD_DIR)/ps4-gnm-completion-sampler-test
.PHONY: test-ps4-gnm-completion-sampler ps4-gnm-completion-sampler-compile
test-ps4: test-ps4-gnm-completion-sampler

$(PS4_GNM_COMPLETION_SAMPLER_TEST): tests/ps4_gnm_completion_sampler_test.cpp src/platform/ps4/display/ingame/GnmCompletionSampler.cpp src/platform/ps4/display/ingame/GnmCompletionSampler.hpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_completion_sampler_test.cpp src/platform/ps4/display/ingame/GnmCompletionSampler.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp -o $@

test-ps4-gnm-completion-sampler: $(PS4_GNM_COMPLETION_SAMPLER_TEST)
	./$(PS4_GNM_COMPLETION_SAMPLER_TEST)

ps4-gnm-completion-sampler-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmCompletionSampler.cpp -o $(PS4_BUILD_DIR)/GnmCompletionSampler.cross.o

PS4_VIDEOOUT_REGISTRATION_ADAPTER_TEST := $(PS4_BUILD_DIR)/ps4-videoout-registration-adapter-test
.PHONY: test-ps4-videoout-registration-adapter ps4-videoout-registration-adapter-compile
test-ps4: test-ps4-videoout-registration-adapter

$(PS4_VIDEOOUT_REGISTRATION_ADAPTER_TEST): tests/ps4_videoout_registration_adapter_test.cpp src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_videoout_registration_adapter_test.cpp src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp -pthread -o $@

test-ps4-videoout-registration-adapter: $(PS4_VIDEOOUT_REGISTRATION_ADAPTER_TEST)
	./$(PS4_VIDEOOUT_REGISTRATION_ADAPTER_TEST)

ps4-videoout-registration-adapter-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/orbis/VideoOut.h"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp -o $(PS4_BUILD_DIR)/VideoOutRegistrationTracker.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp -o $(PS4_BUILD_DIR)/VideoOutRegistrationAdapter.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeVideoOutRegistrationRead.cpp -o $(PS4_BUILD_DIR)/NativeVideoOutRegistrationRead.cross.o

PS4_PASSIVE_GNM_OBSERVER_TEST := $(PS4_BUILD_DIR)/ps4-passive-gnm-observer-test
PS4_PASSIVE_VIDEOOUT_OBSERVER_TEST := $(PS4_BUILD_DIR)/ps4-passive-videoout-observer-test
.PHONY: test-ps4-passive-observers ps4-passive-observers-compile
test-ps4: test-ps4-passive-observers

$(PS4_PASSIVE_GNM_OBSERVER_TEST): tests/ps4_passive_gnm_observer_test.cpp src/platform/ps4/display/ingame/PassiveGnmObserver.cpp src/platform/ps4/display/ingame/PassiveGnmObserver.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_passive_gnm_observer_test.cpp src/platform/ps4/display/ingame/PassiveGnmObserver.cpp -o $@

$(PS4_PASSIVE_VIDEOOUT_OBSERVER_TEST): tests/ps4_passive_videoout_observer_test.cpp src/platform/ps4/display/ingame/PassiveVideoOutObserver.cpp src/platform/ps4/display/ingame/PassiveVideoOutObserver.hpp src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_passive_videoout_observer_test.cpp src/platform/ps4/display/ingame/PassiveVideoOutObserver.cpp src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp -pthread -o $@

test-ps4-passive-observers: $(PS4_PASSIVE_GNM_OBSERVER_TEST) $(PS4_PASSIVE_VIDEOOUT_OBSERVER_TEST)
	./$(PS4_PASSIVE_GNM_OBSERVER_TEST)
	./$(PS4_PASSIVE_VIDEOOUT_OBSERVER_TEST)

ps4-passive-observers-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/PassiveGnmObserver.cpp -o $(PS4_BUILD_DIR)/PassiveGnmObserver.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/PassiveVideoOutObserver.cpp -o $(PS4_BUILD_DIR)/PassiveVideoOutObserver.cross.o

PS4_NATIVE_PASSIVE_GNM_CALLBACK_TEST := $(PS4_BUILD_DIR)/ps4-native-passive-gnm-callback-test
.PHONY: test-ps4-native-passive-gnm-callback ps4-native-passive-gnm-callback-compile
test-ps4: test-ps4-native-passive-gnm-callback

$(PS4_NATIVE_PASSIVE_GNM_CALLBACK_TEST): tests/ps4_native_passive_gnm_callback_test.cpp tests/ps4_native_import_fakes/orbis/GnmDriver.h src/platform/ps4/display/ingame/NativePassiveGnmCallback.cpp src/platform/ps4/display/ingame/NativePassiveGnmCallback.hpp src/platform/ps4/display/ingame/PassiveGnmObserver.cpp src/platform/ps4/display/ingame/NativeGnmSubmitReads.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_import_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_passive_gnm_callback_test.cpp src/platform/ps4/display/ingame/NativePassiveGnmCallback.cpp src/platform/ps4/display/ingame/PassiveGnmObserver.cpp -pthread -o $@

test-ps4-native-passive-gnm-callback: $(PS4_NATIVE_PASSIVE_GNM_CALLBACK_TEST)
	./$(PS4_NATIVE_PASSIVE_GNM_CALLBACK_TEST)

ps4-native-passive-gnm-callback-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativePassiveGnmCallback.cpp -o $(PS4_BUILD_DIR)/NativePassiveGnmCallback.cross.o

PS4_GNM_POST_TAIL_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-gnm-post-tail-probe-test
.PHONY: test-ps4-gnm-post-tail-probe ps4-gnm-post-tail-probe-compile
test-ps4: test-ps4-gnm-post-tail-probe

$(PS4_GNM_POST_TAIL_PROBE_TEST): tests/ps4_gnm_post_tail_probe_test.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.hpp src/platform/ps4/display/ingame/GnmFlipTailObservation.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/ps4_gnm_post_tail_probe_test.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp -o $@

test-ps4-gnm-post-tail-probe: $(PS4_GNM_POST_TAIL_PROBE_TEST)
	./$(PS4_GNM_POST_TAIL_PROBE_TEST)

ps4-gnm-post-tail-probe-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmPostTailProbe.cpp -o $(PS4_BUILD_DIR)/GnmPostTailProbe.cross.o

PS4_NATIVE_PASSIVE_VIDEOOUT_CALLBACK_TEST := $(PS4_BUILD_DIR)/ps4-native-passive-videoout-callback-test
.PHONY: test-ps4-native-passive-videoout-callback ps4-native-passive-videoout-callback-compile
test-ps4: test-ps4-native-passive-videoout-callback

$(PS4_NATIVE_PASSIVE_VIDEOOUT_CALLBACK_TEST): tests/ps4_native_passive_videoout_callback_test.cpp tests/ps4_native_import_fakes/orbis/VideoOut.h src/platform/ps4/display/ingame/NativePassiveVideoOutCallback.cpp src/platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp src/platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp src/platform/ps4/display/ingame/PassiveVideoOutObserver.cpp src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_import_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_passive_videoout_callback_test.cpp src/platform/ps4/display/ingame/NativePassiveVideoOutCallback.cpp src/platform/ps4/display/ingame/PassiveVideoOutObserver.cpp src/platform/ps4/display/ingame/VideoOutRegistrationAdapter.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutSurfaceVerifier.cpp -pthread -o $@

test-ps4-native-passive-videoout-callback: $(PS4_NATIVE_PASSIVE_VIDEOOUT_CALLBACK_TEST)
	./$(PS4_NATIVE_PASSIVE_VIDEOOUT_CALLBACK_TEST)

ps4-native-passive-videoout-callback-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativePassiveVideoOutCallback.cpp -o $(PS4_BUILD_DIR)/NativePassiveVideoOutCallback.cross.o

PS4_ONE_SHOT_RELRO_TEST := $(PS4_BUILD_DIR)/ps4-one-shot-relro-install-test
.PHONY: test-ps4-one-shot-relro-install ps4-one-shot-relro-install-compile
test-ps4: test-ps4-one-shot-relro-install

$(PS4_ONE_SHOT_RELRO_TEST): tests/ps4_one_shot_relro_install_test.cpp src/platform/ps4/display/ingame/OneShotRelroInstall.cpp src/platform/ps4/display/ingame/OneShotRelroInstall.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_one_shot_relro_install_test.cpp src/platform/ps4/display/ingame/OneShotRelroInstall.cpp -o $@

test-ps4-one-shot-relro-install: $(PS4_ONE_SHOT_RELRO_TEST)
	./$(PS4_ONE_SHOT_RELRO_TEST)

ps4-one-shot-relro-install-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/OneShotRelroInstall.cpp -o $(PS4_BUILD_DIR)/OneShotRelroInstall.cross.o

PS4_GNM_TERMINAL_FENCE_TAIL_TEST := $(PS4_BUILD_DIR)/ps4-gnm-terminal-fence-tail-test
.PHONY: test-ps4-gnm-terminal-fence-tail ps4-gnm-terminal-fence-tail-compile
test-ps4: test-ps4-gnm-terminal-fence-tail

$(PS4_GNM_TERMINAL_FENCE_TAIL_TEST): tests/ps4_gnm_terminal_fence_tail_test.cpp src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp src/platform/ps4/display/ingame/GnmTerminalFenceTail.hpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_gnm_terminal_fence_tail_test.cpp src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp -o $@

test-ps4-gnm-terminal-fence-tail: $(PS4_GNM_TERMINAL_FENCE_TAIL_TEST)
	./$(PS4_GNM_TERMINAL_FENCE_TAIL_TEST)

ps4-gnm-terminal-fence-tail-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp -o $(PS4_BUILD_DIR)/GnmTerminalFenceTail.cross.o

PS4_NATIVE_ONE_SHOT_RELRO_TEST := $(PS4_BUILD_DIR)/ps4-native-one-shot-relro-install-test
.PHONY: test-ps4-native-one-shot-relro-install ps4-native-one-shot-relro-install-compile
test-ps4: test-ps4-native-one-shot-relro-install

$(PS4_NATIVE_ONE_SHOT_RELRO_TEST): tests/ps4_native_one_shot_relro_install_test.cpp tests/ps4_native_relro_fakes/orbis/libkernel.h src/platform/ps4/display/ingame/NativeOneShotRelroInstall.cpp src/platform/ps4/display/ingame/NativeOneShotRelroInstall.hpp src/platform/ps4/display/ingame/OneShotRelroInstall.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_relro_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_one_shot_relro_install_test.cpp src/platform/ps4/display/ingame/NativeOneShotRelroInstall.cpp src/platform/ps4/display/ingame/OneShotRelroInstall.cpp -o $@

test-ps4-native-one-shot-relro-install: $(PS4_NATIVE_ONE_SHOT_RELRO_TEST)
	./$(PS4_NATIVE_ONE_SHOT_RELRO_TEST)

ps4-native-one-shot-relro-install-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeOneShotRelroInstall.cpp -o $(PS4_BUILD_DIR)/NativeOneShotRelroInstall.cross.o

PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST := $(PS4_BUILD_DIR)/ps4-native-integrated-gnm-callback-test
PS4_NATIVE_INTEGRATED_GNM_COMPLETION_SOURCES := src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp src/platform/ps4/display/ingame/GnmCompletionSampler.cpp src/platform/ps4/display/ingame/NativeFlipEventCompletion.cpp
PS4_NATIVE_INTEGRATED_GNM_TERMINAL_SOURCE := src/platform/ps4/display/ingame/NativeGnmTerminalFence.cpp src/platform/ps4/display/ingame/NativeGnmTerminalObservation.cpp
.PHONY: test-ps4-native-integrated-gnm-callback ps4-native-integrated-gnm-callback-compile
test-ps4: test-ps4-native-integrated-gnm-callback

$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST): tests/ps4_native_integrated_gnm_callback_test.cpp tests/ps4_native_import_fakes/orbis/GnmDriver.h src/platform/ps4/display/ingame/NativeIntegratedGnmCallback.cpp src/platform/ps4/display/ingame/NativeIntegratedGnmCallback.hpp src/platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp src/platform/ps4/display/ingame/NativeGnmSubmitTrace.hpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) $(PS4_NATIVE_INTEGRATED_GNM_COMPLETION_SOURCES) $(PS4_NATIVE_INTEGRATED_GNM_TERMINAL_SOURCE) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_import_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_integrated_gnm_callback_test.cpp src/platform/ps4/display/ingame/NativeIntegratedGnmCallback.cpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) $(PS4_NATIVE_INTEGRATED_GNM_COMPLETION_SOURCES) $(PS4_NATIVE_INTEGRATED_GNM_TERMINAL_SOURCE) -pthread -o $@

test-ps4-native-integrated-gnm-callback: $(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST)
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-six-slots
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-gate-before-attempt
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-poll-race
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-ready-poll-race
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-fence-read-race
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-reentrant-submit
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-inactive-mailbox
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-ambiguous
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-rebind
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-invalid-status
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) production-ring-post-submit-change
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST)
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) gate-race
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) cold-start
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) observation-fail
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) pending-tail
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) existing-tail-once
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) existing-tail-burst
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) existing-tail-burst-expiry
	./$(PS4_NATIVE_INTEGRATED_GNM_CALLBACK_TEST) existing-tail-burst-prepare-expiry

ps4-native-integrated-gnm-callback-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeIntegratedGnmCallback.cpp -o $(PS4_BUILD_DIR)/NativeIntegratedGnmCallback.cross.o

PS4_NATIVE_GNM_SUBMIT_TRACE_TEST := $(PS4_BUILD_DIR)/ps4-native-gnm-submit-trace-test
.PHONY: test-ps4-native-gnm-submit-trace
test-ps4: test-ps4-native-gnm-submit-trace

$(PS4_NATIVE_GNM_SUBMIT_TRACE_TEST): tests/ps4_native_gnm_submit_trace_test.cpp src/platform/ps4/display/ingame/NativeGnmSubmitTrace.hpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_gnm_submit_trace_test.cpp -pthread -o $@

test-ps4-native-gnm-submit-trace: $(PS4_NATIVE_GNM_SUBMIT_TRACE_TEST)
	./$(PS4_NATIVE_GNM_SUBMIT_TRACE_TEST)

.PHONY: ps4-ingame-link-check
ps4-ingame-link-check:
	OO_PS4_TOOLCHAIN="$(OO_PS4_TOOLCHAIN)" GOLDHEN_SDK="$(GOLDHEN_SDK)" bash src/platform/ps4/game/build-ingame-link-check.sh

PS4_NATIVE_INGAME_PRESENTER_LIFETIME_TEST := $(PS4_BUILD_DIR)/ps4-native-ingame-presenter-lifetime-test
.PHONY: test-ps4-native-ingame-presenter-lifetime
test-ps4: test-ps4-native-ingame-presenter-lifetime

$(PS4_NATIVE_INGAME_PRESENTER_LIFETIME_TEST): tests/ps4_native_ingame_presenter_lifetime_test.cpp src/platform/ps4/game/NativeIngamePresenterLifetime.hpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_ingame_presenter_lifetime_test.cpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) -pthread -o $@

test-ps4-native-ingame-presenter-lifetime: $(PS4_NATIVE_INGAME_PRESENTER_LIFETIME_TEST)
	./$(PS4_NATIVE_INGAME_PRESENTER_LIFETIME_TEST)

PS4_NATIVE_INGAME_CONSUMER_EVIDENCE_TEST := $(PS4_BUILD_DIR)/ps4-native-ingame-consumer-evidence-test
.PHONY: test-ps4-native-ingame-consumer-evidence
test-ps4: test-ps4-native-ingame-consumer-evidence

$(PS4_NATIVE_INGAME_CONSUMER_EVIDENCE_TEST): tests/ps4_native_ingame_consumer_evidence_test.cpp src/platform/ps4/game/NativeIngameConsumerEvidence.hpp src/platform/ps4/game/RuntimeDisplayGate.cpp src/platform/ps4/game/RuntimeDisplayGate.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_ingame_consumer_evidence_test.cpp src/platform/ps4/game/RuntimeDisplayGate.cpp -pthread -o $@

test-ps4-native-ingame-consumer-evidence: $(PS4_NATIVE_INGAME_CONSUMER_EVIDENCE_TEST)
	./$(PS4_NATIVE_INGAME_CONSUMER_EVIDENCE_TEST)

PS4_NATIVE_INGAME_CONSUMER_SOURCE_ADAPTER_TEST := $(PS4_BUILD_DIR)/ps4-native-ingame-consumer-source-adapter-test
.PHONY: test-ps4-native-ingame-consumer-source-adapter ps4-native-ingame-consumer-source-adapter-compile
test-ps4: test-ps4-native-ingame-consumer-source-adapter

$(PS4_NATIVE_INGAME_CONSUMER_SOURCE_ADAPTER_TEST): tests/ps4_native_ingame_consumer_source_adapter_test.cpp src/platform/ps4/game/NativeIngameConsumerSourceAdapter.cpp src/platform/ps4/game/NativeIngameConsumerSourceAdapter.hpp src/platform/ps4/display/ingame/NativeVideoOutInstallationGate.hpp src/platform/ps4/display/ingame/GnmResourceOwner.cpp src/platform/ps4/display/ingame/GnmResourceOwner.hpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp src/platform/ps4/game/RuntimeDisplayGate.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_ingame_consumer_source_adapter_test.cpp src/platform/ps4/game/NativeIngameConsumerSourceAdapter.cpp src/platform/ps4/game/RuntimeDisplayGate.cpp src/platform/ps4/display/ingame/GnmResourceOwner.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/VideoOutRegistrationTracker.cpp -pthread -o $@

test-ps4-native-ingame-consumer-source-adapter: $(PS4_NATIVE_INGAME_CONSUMER_SOURCE_ADAPTER_TEST)
	./$(PS4_NATIVE_INGAME_CONSUMER_SOURCE_ADAPTER_TEST)

ps4-native-ingame-consumer-source-adapter-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/game/NativeIngameConsumerSourceAdapter.cpp -o $(PS4_BUILD_DIR)/NativeIngameConsumerSourceAdapter.cross.o

PS4_GNM_COMPLETION_PROTOCOL_TEST := $(PS4_BUILD_DIR)/ps4-gnm-completion-protocol-test
PS4_GNM_TERMINAL_PACKET_MATERIALIZATION_TEST := $(PS4_BUILD_DIR)/ps4-gnm-terminal-packet-materialization-test
.PHONY: test-ps4-gnm-completion-protocol test-ps4-gnm-terminal-packet-materialization ps4-gnm-completion-protocol-compile ps4-gnm-terminal-packet-materialization-compile
test-ps4: test-ps4-gnm-completion-protocol test-ps4-gnm-terminal-packet-materialization

$(PS4_GNM_COMPLETION_PROTOCOL_TEST): tests/ps4_gnm_completion_protocol_test.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.hpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_gnm_completion_protocol_test.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp -o $@

test-ps4-gnm-completion-protocol: $(PS4_GNM_COMPLETION_PROTOCOL_TEST)
	./$(PS4_GNM_COMPLETION_PROTOCOL_TEST)

ps4-gnm-completion-protocol-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp -o $(PS4_BUILD_DIR)/GnmCompletionProtocol.cross.o

$(PS4_GNM_TERMINAL_PACKET_MATERIALIZATION_TEST): tests/ps4_gnm_terminal_packet_materialization_test.cpp src/platform/ps4/display/ingame/GnmTerminalPacketMaterialization.cpp src/platform/ps4/display/ingame/GnmTerminalPacketMaterialization.hpp src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_gnm_terminal_packet_materialization_test.cpp src/platform/ps4/display/ingame/GnmTerminalPacketMaterialization.cpp src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp -o $@

test-ps4-gnm-terminal-packet-materialization: $(PS4_GNM_TERMINAL_PACKET_MATERIALIZATION_TEST)
	./$(PS4_GNM_TERMINAL_PACKET_MATERIALIZATION_TEST)

ps4-gnm-terminal-packet-materialization-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/GnmTerminalPacketMaterialization.cpp -o $(PS4_BUILD_DIR)/GnmTerminalPacketMaterialization.cross.o

PS4_GNM_OWNER_RETIREMENT_TEST := $(PS4_BUILD_DIR)/ps4-gnm-owner-retirement-test
.PHONY: test-ps4-gnm-owner-retirement
test-ps4: test-ps4-gnm-owner-retirement

$(PS4_GNM_OWNER_RETIREMENT_TEST): tests/ps4_gnm_owner_retirement_test.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.hpp src/platform/ps4/display/ingame/GnmResourceOwner.hpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_gnm_owner_retirement_test.cpp $(PS4_GNM_SUBMIT_ADAPTER_SOURCES) src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp -pthread -o $@

test-ps4-gnm-owner-retirement: $(PS4_GNM_OWNER_RETIREMENT_TEST)
	./$(PS4_GNM_OWNER_RETIREMENT_TEST)

PS4_NATIVE_GNM_TERMINAL_FENCE_TEST := $(PS4_BUILD_DIR)/ps4-native-gnm-terminal-fence-test
.PHONY: test-ps4-native-gnm-terminal-fence ps4-native-gnm-terminal-fence-compile
test-ps4: test-ps4-native-gnm-terminal-fence

$(PS4_NATIVE_GNM_TERMINAL_FENCE_TEST): tests/ps4_native_gnm_terminal_fence_test.cpp tests/ps4_native_gnm_fakes/orbis/libkernel.h src/platform/ps4/display/ingame/NativeGnmTerminalFence.cpp src/platform/ps4/display/ingame/NativeGnmTerminalFence.hpp src/platform/ps4/display/ingame/NativeGnmTerminalFenceRead.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_gnm_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_gnm_terminal_fence_test.cpp src/platform/ps4/display/ingame/NativeGnmTerminalFence.cpp src/platform/ps4/display/ingame/NativeGnmTerminalFenceRead.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp -o $@

test-ps4-native-gnm-terminal-fence: $(PS4_NATIVE_GNM_TERMINAL_FENCE_TEST)
	./$(PS4_NATIVE_GNM_TERMINAL_FENCE_TEST)

ps4-native-gnm-terminal-fence-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmTerminalFence.cpp -o $(PS4_BUILD_DIR)/NativeGnmTerminalFence.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmTerminalFenceRead.cpp -o $(PS4_BUILD_DIR)/NativeGnmTerminalFenceRead.cross.o

PS4_NATIVE_GNM_TERMINAL_OBSERVATION_TEST := $(PS4_BUILD_DIR)/ps4-native-gnm-terminal-observation-test
PS4_NATIVE_GNM_TERMINAL_OBSERVATION_SOURCES := src/platform/ps4/display/ingame/NativeGnmTerminalObservation.cpp src/platform/ps4/display/ingame/NativeGnmTerminalFence.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/GnmCompletionProtocol.cpp src/platform/ps4/display/ingame/GnmFlipTailObservation.cpp src/platform/ps4/display/ingame/GnmPostTailProbe.cpp src/platform/ps4/display/ingame/GnmFlipTail.cpp
.PHONY: test-ps4-native-gnm-terminal-observation ps4-native-gnm-terminal-observation-compile
test-ps4: test-ps4-native-gnm-terminal-observation

$(PS4_NATIVE_GNM_TERMINAL_OBSERVATION_TEST): tests/ps4_native_gnm_terminal_observation_test.cpp src/platform/ps4/display/ingame/NativeGnmTerminalObservation.hpp $(PS4_NATIVE_GNM_TERMINAL_OBSERVATION_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_gnm_terminal_observation_test.cpp $(PS4_NATIVE_GNM_TERMINAL_OBSERVATION_SOURCES) -o $@

test-ps4-native-gnm-terminal-observation: $(PS4_NATIVE_GNM_TERMINAL_OBSERVATION_TEST)
	./$(PS4_NATIVE_GNM_TERMINAL_OBSERVATION_TEST)

ps4-native-gnm-terminal-observation-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmTerminalObservation.cpp -o $(PS4_BUILD_DIR)/NativeGnmTerminalObservation.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeGnmTerminalObservationRead.cpp -o $(PS4_BUILD_DIR)/NativeGnmTerminalObservationRead.cross.o

PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST := $(PS4_BUILD_DIR)/ps4-native-ingame-import-activation-test
.PHONY: test-ps4-native-ingame-import-activation ps4-native-ingame-import-activation-compile
test-ps4: test-ps4-native-ingame-import-activation

$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST): tests/ps4_native_ingame_import_activation_test.cpp src/platform/ps4/display/ingame/NativeIngameImportActivation.cpp src/platform/ps4/display/ingame/NativeIngameImportActivation.hpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp src/platform/ps4/display/ingame/PassiveImportInspection.hpp src/platform/ps4/display/ingame/ProcessLifetimeImportPin.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_import_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_ingame_import_activation_test.cpp src/platform/ps4/display/ingame/NativeIngameImportActivation.cpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp -pthread -o $@

test-ps4-native-ingame-import-activation: $(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST)
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST)
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST) observer-failure
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST) observer-drift
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST) gnm-failure
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST) process-drift
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST) unload-first
	./$(PS4_NATIVE_INGAME_IMPORT_ACTIVATION_TEST) unload-race

ps4-native-ingame-import-activation-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeIngameImportActivation.cpp -o $(PS4_BUILD_DIR)/NativeIngameImportActivation.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeIngameImportActivationNative.cpp -o $(PS4_BUILD_DIR)/NativeIngameImportActivationNative.cross.o

PS4_NATIVE_ONE_SHOT_ACTIVATION_TEST := $(PS4_BUILD_DIR)/ps4-native-one-shot-activation-test
PS4_EARLY_IMPORT_READINESS_TEST := $(PS4_BUILD_DIR)/ps4-early-import-readiness-test
PS4_EARLY_MODULE_INVENTORY_TEST := $(PS4_BUILD_DIR)/ps4-early-module-inventory-test
PS4_EARLY_MODULE_ADDRESS_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-early-module-address-probe-test
PS4_NATIVE_ONE_SHOT_ACTIVATION_SOURCES := src/platform/ps4/game/NativeOneShotActivation.cpp src/platform/ps4/display/ingame/NativeIngameImportActivation.cpp src/platform/ps4/display/ingame/PassiveImportInspection.cpp src/platform/ps4/display/ingame/GnmResourceOwner.cpp src/platform/ps4/display/ingame/GnmPublishPolicy.cpp src/platform/ps4/display/ingame/GnmMemory.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/platform/ps4/display/ingame/GnmSlotRetirement.cpp src/platform/ps4/display/ingame/NativeFlipEventCompletion.cpp
.PHONY: test-ps4-native-one-shot-activation ps4-native-one-shot-activation-compile
test-ps4: test-ps4-native-one-shot-activation
test-ps4: test-ps4-early-import-readiness
test-ps4: test-ps4-early-module-inventory

$(PS4_EARLY_IMPORT_READINESS_TEST): tests/ps4_early_import_readiness_test.cpp src/platform/ps4/game/EarlyImportReadiness.cpp src/platform/ps4/game/EarlyImportReadiness.hpp src/platform/ps4/display/ingame/NativePassiveImportFailure.hpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_early_import_readiness_test.cpp src/platform/ps4/game/EarlyImportReadiness.cpp -o $@

.PHONY: test-ps4-early-import-readiness
test-ps4-early-import-readiness: $(PS4_EARLY_IMPORT_READINESS_TEST)
	./$(PS4_EARLY_IMPORT_READINESS_TEST)

$(PS4_EARLY_MODULE_INVENTORY_TEST): tests/ps4_early_module_inventory_test.cpp src/platform/ps4/game/EarlyModuleInventory.cpp src/platform/ps4/game/EarlyModuleInventory.hpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_early_module_inventory_test.cpp src/platform/ps4/game/EarlyModuleInventory.cpp -o $@

.PHONY: test-ps4-early-module-inventory
test-ps4-early-module-inventory: $(PS4_EARLY_MODULE_INVENTORY_TEST)
	./$(PS4_EARLY_MODULE_INVENTORY_TEST)

$(PS4_EARLY_MODULE_ADDRESS_PROBE_TEST): tests/ps4_early_module_address_probe_test.cpp src/platform/ps4/game/EarlyModuleAddressProbe.cpp src/platform/ps4/game/EarlyModuleAddressProbe.hpp src/platform/ps4/display/ingame/KernelModuleInfoExAbi.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_early_module_address_probe_test.cpp src/platform/ps4/game/EarlyModuleAddressProbe.cpp -o $@

test-ps4-early-module-address-probe: $(PS4_EARLY_MODULE_ADDRESS_PROBE_TEST)
	./$(PS4_EARLY_MODULE_ADDRESS_PROBE_TEST)

.PHONY: test-ps4-early-module-address-probe
test-ps4: test-ps4-early-module-address-probe

$(PS4_NATIVE_ONE_SHOT_ACTIVATION_TEST): tests/ps4_native_one_shot_activation_test.cpp src/platform/ps4/game/NativeOneShotActivation.hpp $(PS4_NATIVE_ONE_SHOT_ACTIVATION_SOURCES) | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -Itests/ps4_native_import_fakes $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_one_shot_activation_test.cpp $(PS4_NATIVE_ONE_SHOT_ACTIVATION_SOURCES) -pthread -o $@

test-ps4-native-one-shot-activation: $(PS4_NATIVE_ONE_SHOT_ACTIVATION_TEST)
	@for mode in missing-frame invalid-ownership invalid-mode observed-base-rejected used-presenter allocation-failure videoout-failure gnm-failure gnm-failure-after-pin frame-changed partial-install success burst-success burst-allocation-failure burst-default-rejected burst-invalid-count production-success; do ./$(PS4_NATIVE_ONE_SHOT_ACTIVATION_TEST) "$$mode" || exit 1; done

ps4-native-one-shot-activation-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -fexceptions -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/game/NativeOneShotActivation.cpp -o $(PS4_BUILD_DIR)/NativeOneShotActivation.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -fexceptions -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/game/NativeOneShotActivationNative.cpp -o $(PS4_BUILD_DIR)/NativeOneShotActivationNative.cross.o

PS4_EARLY_MENU_FRAME_TEST := $(PS4_BUILD_DIR)/ps4-early-menu-frame-test
PS4_EARLY_MENU_FRAME_SOURCES := src/platform/ps4/game/EarlyMenuFrame.cpp src/platform/ps4/input/PadMenuSession.cpp src/platform/ps4/input/PadInput.cpp src/platform/ps4/transport/RasterFrame.cpp src/platform/ps4/display/ingame/FrameMailbox.cpp src/overlay/BoxFrame.cpp $(PS4_SHARED_UI_SOURCES)
.PHONY: test-ps4-early-menu-frame
test-ps4: test-ps4-early-menu-frame

$(PS4_EARLY_MENU_FRAME_TEST): tests/ps4_early_menu_frame_test.cpp src/platform/ps4/game/EarlyMenuFrame.hpp $(PS4_EARLY_MENU_FRAME_SOURCES) $(BUILD_DIR)/math/Finite.o | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_early_menu_frame_test.cpp $(PS4_EARLY_MENU_FRAME_SOURCES) $(BUILD_DIR)/math/Finite.o -pthread -o $@

test-ps4-early-menu-frame: $(PS4_EARLY_MENU_FRAME_TEST)
	./$(PS4_EARLY_MENU_FRAME_TEST)

PS4_EARLY_COLOR_PROBE_TEST := $(PS4_BUILD_DIR)/ps4-early-color-probe-test
.PHONY: test-ps4-early-color-probe
test-ps4: test-ps4-early-color-probe

$(PS4_EARLY_COLOR_PROBE_TEST): tests/ps4_early_color_probe_test.cpp src/platform/ps4/game/EarlyColorProbe.cpp src/platform/ps4/game/EarlyColorProbe.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DWINSHIPPING_PS4=1 tests/ps4_early_color_probe_test.cpp src/platform/ps4/game/EarlyColorProbe.cpp -o $@

test-ps4-early-color-probe: $(PS4_EARLY_COLOR_PROBE_TEST)
	./$(PS4_EARLY_COLOR_PROBE_TEST)
PS4_GNM_POST_SUBMIT_FENCE_CANDIDATE_TEST := $(PS4_BUILD_DIR)/ps4-gnm-post-submit-fence-candidate-test
.PHONY: test-ps4-gnm-post-submit-fence-candidate
test-ps4: test-ps4-gnm-post-submit-fence-candidate

$(PS4_GNM_POST_SUBMIT_FENCE_CANDIDATE_TEST): tests/ps4_gnm_post_submit_fence_candidate_test.cpp src/platform/ps4/display/ingame/GnmPostSubmitFenceCandidate.cpp src/platform/ps4/display/ingame/GnmPostSubmitFenceCandidate.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_gnm_post_submit_fence_candidate_test.cpp src/platform/ps4/display/ingame/GnmPostSubmitFenceCandidate.cpp -o $@

test-ps4-gnm-post-submit-fence-candidate: $(PS4_GNM_POST_SUBMIT_FENCE_CANDIDATE_TEST)
	./$(PS4_GNM_POST_SUBMIT_FENCE_CANDIDATE_TEST)

PS4_NATIVE_FLIP_EVENT_COMPLETION_TEST := $(PS4_BUILD_DIR)/ps4-native-flip-event-completion-test
.PHONY: test-ps4-native-flip-event-completion ps4-native-flip-event-completion-compile
test-ps4: test-ps4-native-flip-event-completion

$(PS4_NATIVE_FLIP_EVENT_COMPLETION_TEST): tests/ps4_native_flip_event_completion_test.cpp src/platform/ps4/display/ingame/NativeFlipEventCompletion.cpp src/platform/ps4/display/ingame/NativeFlipEventCompletion.hpp | $(BUILD_DIR)
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Werror tests/ps4_native_flip_event_completion_test.cpp src/platform/ps4/display/ingame/NativeFlipEventCompletion.cpp -pthread -o $@

test-ps4-native-flip-event-completion: $(PS4_NATIVE_FLIP_EVENT_COMPLETION_TEST)
	./$(PS4_NATIVE_FLIP_EVENT_COMPLETION_TEST)

ps4-native-flip-event-completion-compile:
	test -f "$(OO_PS4_TOOLCHAIN)/include/c++/v1/cstdint"
	mkdir -p $(PS4_BUILD_DIR)
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeFlipEventCompletion.cpp -o $(PS4_BUILD_DIR)/NativeFlipEventCompletion.cross.o
	clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -nostdinc++ -isysroot "$(OO_PS4_TOOLCHAIN)" -isystem "$(OO_PS4_TOOLCHAIN)/include" -isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -Isrc -c src/platform/ps4/display/ingame/NativeFlipEventCompletionNative.cpp -o $(PS4_BUILD_DIR)/NativeFlipEventCompletionNative.cross.o
ps4-headless-agent:
	./src/platform/ps4/agent/build.sh

.PHONY: ps4-headless-agent test-ps4-agent

test-ps4-agent:
	mkdir -p $(PS4_BUILD_DIR)
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_cannon_flight_test.cpp src/platform/ps4/display/shell/runtime/VehicleFlightPlan.cpp -o $(PS4_BUILD_DIR)/ps4-cannon-flight-test
	$(PS4_BUILD_DIR)/ps4-cannon-flight-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_chest_candidate_cache_test.cpp src/platform/ps4/agent/CannonTarget.cpp -o $(PS4_BUILD_DIR)/ps4-chest-candidate-cache-test
	$(PS4_BUILD_DIR)/ps4-chest-candidate-cache-test
	python3 -m unittest tests/ps4_mac_reason_probe_test.py
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Itests/mac_fakes -Isrc tests/ps4_agent_entry_test.cpp src/platform/ps4/agent/Entry.cpp -o $(PS4_BUILD_DIR)/ps4-agent-entry-test
	$(PS4_BUILD_DIR)/ps4-agent-entry-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -fcf-protection=none -Itests/mac_fakes -Isrc tests/ps4_mac_module_maps_test.cpp src/platform/ps4/mac/MacModuleMaps.cpp -o $(PS4_BUILD_DIR)/ps4-mac-module-maps-test
	$(PS4_BUILD_DIR)/ps4-mac-module-maps-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_mac_install_plan_test.cpp -o $(PS4_BUILD_DIR)/ps4-mac-install-plan-test
	$(PS4_BUILD_DIR)/ps4-mac-install-plan-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_mac_fail_closed_test.cpp -o $(PS4_BUILD_DIR)/ps4-mac-fail-closed-test
	$(PS4_BUILD_DIR)/ps4-mac-fail-closed-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_camera_snap_test.cpp src/platform/ps4/display/shell/runtime/CameraSnap.cpp -o $(PS4_BUILD_DIR)/ps4-camera-snap-test
	$(PS4_BUILD_DIR)/ps4-camera-snap-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_manual_chest_geometry_test.cpp src/platform/ps4/display/shell/runtime/ManualChestGeometry.cpp -o $(PS4_BUILD_DIR)/ps4-manual-chest-geometry-test
	$(PS4_BUILD_DIR)/ps4-manual-chest-geometry-test
	bash tests/run_ps4_oriented_cannon_placement_test.sh
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_wall_clock_test.cpp src/platform/ps4/display/shell/runtime/WallClock.cpp -o $(PS4_BUILD_DIR)/ps4-wall-clock-test
	$(PS4_BUILD_DIR)/ps4-wall-clock-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_chest_interact_debug_test.cpp src/platform/ps4/display/shell/runtime/ChestInteractDebug.cpp src/platform/ps4/agent/GameObjects.cpp src/platform/ps4/agent/CommandWire.cpp -o $(PS4_BUILD_DIR)/ps4-chest-interact-debug-test
	$(PS4_BUILD_DIR)/ps4-chest-interact-debug-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_vehicle_interact_debug_test.cpp src/platform/ps4/display/shell/runtime/VehicleInteractDebug.cpp src/platform/ps4/agent/GameObjects.cpp src/platform/ps4/agent/CommandWire.cpp -o $(PS4_BUILD_DIR)/ps4-vehicle-interact-debug-test
	$(PS4_BUILD_DIR)/ps4-vehicle-interact-debug-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_agent_test.cpp src/platform/ps4/agent/CannonTarget.cpp src/platform/ps4/agent/CommandWire.cpp src/platform/ps4/agent/CommandRegistry.cpp -o $(PS4_BUILD_DIR)/ps4-agent-test
	$(PS4_BUILD_DIR)/ps4-agent-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_chest_eligibility_test.cpp src/platform/ps4/agent/ChestEligibility.cpp -o $(PS4_BUILD_DIR)/ps4-chest-eligibility-test
	$(PS4_BUILD_DIR)/ps4-chest-eligibility-test
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/ps4_player_avoidance_test.cpp src/platform/ps4/agent/PlayerAvoidance.cpp -o $(PS4_BUILD_DIR)/ps4-player-avoidance-test
	$(PS4_BUILD_DIR)/ps4-player-avoidance-test
