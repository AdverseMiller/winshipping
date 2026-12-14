#!/usr/bin/env bash
set -euo pipefail

object_dir=${1:?Pass the PS4 object directory}
# OpenOrbis can compile floating std::abs as an R_X86_64_PLT32 abs call, truncating fractions to integers.
for name in ManualChestGeometry CannonParkingPlan ManualChestTeleport CameraSnap CannonScanner CannonTarget PlayerAvoidance ActorProbe ActorPreview PlayerPreview CameraProbe PickupProbe PickupPreview; do
    object="$object_dir/$name.o"
    if [[ ! -f $object ]]; then
        printf 'Missing PS4 object for floating absolute-value audit: %s\n' "$object" >&2
        exit 1
    fi
    if objdump -dr "$object" | awk '$2 ~ /^R_X86_64_/ && $3 ~ /^abs([-+]|$)/ { bad = 1 } END { exit !bad }'; then
        printf 'PS4 object calls integer abs from floating geometry: %s\n' "$object" >&2
        exit 1
    fi
done
