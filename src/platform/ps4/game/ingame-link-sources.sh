#!/usr/bin/env bash

# Sourced by build.sh for both the default inert PRX and the offline link check.
repo_root=${repo_root:?Build root must be provided by build.sh}
ingame_dir=$repo_root/src/platform/ps4/display/ingame
sources+=("$ingame_dir/GnmPublishPolicy.cpp" "$ingame_dir/GnmResourceOwner.cpp" "$ingame_dir/GnmSubmitAdapter.cpp")
sources+=("$ingame_dir/NativeGnmMemory.cpp" "$ingame_dir/NativeGnmPublish.cpp" "$ingame_dir/NativeGnmSubmitReads.cpp" "$ingame_dir/NativeIntegratedGnmCallback.cpp")
sources+=("$ingame_dir/NativeOneShotRelroInstall.cpp" "$ingame_dir/OneShotRelroInstall.cpp")
sources+=("$ingame_dir/NativeIngameImportActivation.cpp" "$ingame_dir/NativeIngameImportActivationNative.cpp")
sources+=("$ingame_dir/NativePassiveImportInspection.cpp" "$ingame_dir/PassiveImportInspection.cpp")
sources+=("$ingame_dir/NativePassiveVideoOutCallback.cpp" "$ingame_dir/NativeVideoOutRegistrationRead.cpp" "$ingame_dir/NativeVideoOutSurfaceProtection.cpp")
sources+=("$ingame_dir/PassiveVideoOutObserver.cpp" "$ingame_dir/VideoOutRegistrationAdapter.cpp" "$ingame_dir/VideoOutRegistrationTracker.cpp" "$ingame_dir/VideoOutSurfaceVerifier.cpp")
sources+=("$ingame_dir/GnmCompletionProtocol.cpp" "$ingame_dir/GnmFlipTailObservation.cpp" "$ingame_dir/GnmPostTailProbe.cpp")
sources+=("$ingame_dir/GnmCompletionSampler.cpp" "$ingame_dir/NativeFlipEventCompletion.cpp" "$ingame_dir/NativeFlipEventCompletionNative.cpp")
sources+=("$ingame_dir/NativeGnmTerminalFence.cpp" "$ingame_dir/NativeGnmTerminalFenceRead.cpp" "$ingame_dir/NativeGnmTerminalObservation.cpp" "$ingame_dir/NativeGnmTerminalObservationRead.cpp")
sources+=("$repo_root/src/platform/ps4/game/NativeIngameConsumerSourceAdapter.cpp")
sources+=("$repo_root/src/platform/ps4/game/NativeOneShotActivation.cpp" "$repo_root/src/platform/ps4/game/NativeOneShotActivationNative.cpp")
