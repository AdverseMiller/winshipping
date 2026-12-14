#!/usr/bin/env python3
"""Read native entry points for verified vehicle damage UFunctions from a running title."""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ps4_velocity_function_probe as probe

sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
from ps4ctl.debug import DebugClient


FUNCTIONS = {
    0x8078: ("FortAthenaVehicle", "ManageSpeedDamageMutlipliers"),
    0x8079: ("FortAthenaVehicle", "ModifyIncomingDamage"),
    0x807C: ("FortAthenaVehicle", "OnCollisionHitDamageEffects"),
    0x807E: ("FortAthenaVehicle", "OnDamaged"),
    0x8093: ("FortAthenaVehicle", "OnHitBuildingActor"),
    0x8097: ("FortAthenaVehicle", "OnImpactDamageApplied"),
    0x80D1: ("FortAthenaVehicle", "RequestReliablePhysicsUpdate"),
    0x80D7: ("FortAthenaVehicle", "ServerSetDestructionInfo"),
    0x80D8: ("FortAthenaVehicle", "ServerSetIgnoreAllFallingDamage"),
    0x80E4: ("FortAthenaVehicle", "SetHealthPercent"),
    0x80E5: ("FortAthenaVehicle", "SetIgnoreAllFallingDamage"),
    0x80F1: ("FortAthenaVehicle", "SetShouldDealDamage"),
    0x80F5: ("FortAthenaVehicle", "SetStaticPhysics"),
    0x8EF9: ("FortPlayerControllerZone", "ServerSetVehicleHealth"),
    0x8EFF: ("FortPlayerControllerZone", "SetVehicleHealth"),
    0xCCAB: ("FortVehiclePhysicsCollisionDamageComponent", "HandleOnSKComponentHit"),
    0xC3A5: ("FortPhysicsCollisionHandler", "HandleChaosEventRelayCollisions"),
    0x8A0E: ("FortPhysicsPawn", "RequestVehicleTeleport"),
    0x8A0F: ("FortPhysicsPawn", "ServerMove"),
    0x8A10: ("FortPhysicsPawn", "ServerMoveReliable"),
}

DEFAULTS = {
    0x20868: ("Default__FortPhysicsPawn", "FortPhysicsPawn"),
    0x20869: ("Default__FortAthenaVehicle", "FortAthenaVehicle"),
    0x209C4: ("Default__FortAthenaSKPushCannon", "FortAthenaSKPushCannon"),
    0x21FD5: ("Default__FortVehiclePhysicsCollisionDamageComponent", "FortVehiclePhysicsCollisionDamageComponent"),
}


def object_at(client, pid, base, chunks, count, current_block, index):
    if index >= count: raise ValueError(f"object 0x{index:x} is outside the live array")
    chunk = probe.read_u64(client, pid, chunks + (index // 65536) * 8)
    if not probe.pointer(chunk): raise ValueError(f"object chunk for 0x{index:x} is invalid")
    packed, low = struct.unpack_from("<QI", client.read_memory(pid, chunk + (index % 65536) * 24, 12))
    if packed & 0x1020000000000000: raise ValueError(f"object 0x{index:x} is not resident")
    address = ((packed & 0x3FFF00000000) | low) << 3
    if not probe.pointer(address): raise ValueError(f"object 0x{index:x} pointer is invalid")
    name = probe.name(client, pid, base, probe.read_u32(client, pid, address + 0x18), current_block)
    return address, name


def function_at(client, pid, base, chunks, count, current_block, index, expected_owner, expected_name):
    address, name = object_at(client, pid, base, chunks, count, current_block, index)
    owner = probe.read_u64(client, pid, address + 0x20)
    if not probe.pointer(owner): raise ValueError(f"object 0x{index:x} owner is invalid")
    owner_name = probe.name(client, pid, base, probe.read_u32(client, pid, owner + 0x18), current_block)
    if (owner_name, name) != (expected_owner, expected_name): raise ValueError(f"object 0x{index:x} changed identity: {owner_name}.{name}")
    if "Function" not in probe.class_chain(client, pid, base, address, current_block): raise ValueError(f"object 0x{index:x} is not a UFunction")
    span = probe.read_u32(client, pid, address + 0x58)
    flags = probe.read_u32(client, pid, address + 0xB0)
    entry = probe.read_u64(client, pid, address + 0xD8)
    return span, flags, entry


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--composite", type=Path)
    args = parser.parse_args()
    with DebugClient(args.host, timeout=4) as client:
        info = client.process_info(args.pid)
        foreground = client.foreground_app()
        if info["titleid"] != "CUSA07022" or foreground["pid"] != args.pid or foreground["version"] != "05.28": raise ValueError("unexpected foreground title or build")
        executable = [entry for entry in client.maps(args.pid) if entry[4] == "executable" and entry[3] & 4]
        if len(executable) != 1: raise ValueError("ambiguous title executable")
        base, end = executable[0][:2]
        chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", client.read_memory(args.pid, base + probe.G_OBJECTS, 24))
        if not probe.pointer(chunks) or count <= max(FUNCTIONS) or count > capacity or chunk_count < 1 or chunk_count > chunk_capacity: raise ValueError("invalid object array")
        current_block = probe.read_u32(client, args.pid, base + probe.G_NAMES)
        print(f"pid={args.pid} version={foreground['version']} executable=0x{base:x}-0x{end:x} objects={count}")
        for index, (owner, name) in FUNCTIONS.items():
            span, flags, entry = function_at(client, args.pid, base, chunks, count, current_block, index, owner, name)
            location = f"rva=0x{entry - base:x}" if base <= entry < end else "no native entry" if entry == 0 else "outside title executable"
            match = "unknown"
            if args.composite and base <= entry < end:
                live = client.read_memory(args.pid, entry, 64)
                with args.composite.open("rb") as image:
                    image.seek(0x4000 + entry - base)
                    local = image.read(64)
                match = "yes" if live == local else "no"
            print(f"index=0x{index:x} {owner}.{name} span=0x{span:x} flags=0x{flags:08x} entry=0x{entry:x} {location} composite_match={match}")
        for index, (expected_name, expected_class) in DEFAULTS.items():
            address, name = object_at(client, args.pid, base, chunks, count, current_block, index)
            classes = probe.class_chain(client, args.pid, base, address, current_block)
            if name != expected_name or expected_class not in classes: raise ValueError(f"default object 0x{index:x} changed identity: {name} {classes}")
            vtable = probe.read_u64(client, args.pid, address)
            if not probe.pointer(vtable): raise ValueError(f"default object 0x{index:x} has no vtable")
            for slot in (0x8B0, 0x8C8, 0x8F0, 0x9C8, 0xD78, 0xD80, 0x12D8, 0x12E0, 0x1528):
                entry = probe.read_u64(client, args.pid, vtable + slot)
                location = f"rva=0x{entry - base:x}" if base <= entry < end else "outside title executable"
                match = "unknown"
                if args.composite and base <= entry < end:
                    live = client.read_memory(args.pid, entry, 64)
                    with args.composite.open("rb") as image:
                        image.seek(0x4000 + entry - base)
                        match = "yes" if live == image.read(64) else "no"
                print(f"index=0x{index:x} {name} virtual_0x{slot:x}=0x{entry:x} {location} composite_match={match}")


if __name__ == "__main__": main()
