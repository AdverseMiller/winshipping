#!/usr/bin/env python3
"""Read configured target physics collision damage responses without game writes."""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ps4_velocity_function_probe as probe

sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
from ps4ctl.debug import DebugClient


HANDLER_INDEX = 0x29727
RESPONSE_INDICES = range(0x29728, 0x29747)


def object_details(client, pid, base, chunks, count, current_block, index):
    if index >= count: raise ValueError(f"object index 0x{index:x} out of range")
    chunk = probe.read_u64(client, pid, chunks + (index // 65536) * 8)
    if not probe.pointer(chunk): raise ValueError(f"object chunk for 0x{index:x} is invalid")
    packed, low = struct.unpack("<QI", client.read_memory(pid, chunk + (index % 65536) * 24, 12))
    if packed & 0x1020000000000000: raise ValueError(f"object 0x{index:x} is not resident")
    address = ((packed & 0x3FFF00000000) | low) << 3
    if not probe.pointer(address): raise ValueError(f"object 0x{index:x} pointer is invalid")
    name_id = probe.read_u32(client, pid, address + 0x18)
    try:
        name = probe.name(client, pid, base, name_id, current_block) if name_id else "<none>"
    except ValueError:
        name = f"<unresolved:{name_id:#x}>"
    classes = probe.class_chain(client, pid, base, address, current_block)
    return address, name, classes[0]


def pointer_array(client, pid, address, maximum):
    data, count, capacity = struct.unpack("<Qii", client.read_memory(pid, address, 16))
    if count < 0 or count > maximum or count > capacity: raise ValueError(f"invalid array at 0x{address:x}: count={count} capacity={capacity}")
    if count == 0: return []
    if not probe.pointer(data): raise ValueError(f"invalid array pointer at 0x{address:x}")
    return list(struct.unpack(f"<{count}Q", client.read_memory(pid, data, count * 8)))


def curve_details(client, pid, base, address, current_block):
    if not probe.pointer(address): return None
    name_id = probe.read_u32(client, pid, address + 0x18)
    name = probe.name(client, pid, base, name_id, current_block) if name_id else "None"
    data, count, capacity = struct.unpack("<Qii", client.read_memory(pid, address + 0x60, 16))
    if count < 0 or count > 64 or count > capacity: raise ValueError(f"invalid curve key array at 0x{address:x}")
    if count and not probe.pointer(data): raise ValueError(f"invalid curve key pointer at 0x{address:x}")
    keys = []
    if count:
        raw = client.read_memory(pid, data, count * 28)
        for index in range(count):
            time, value = struct.unpack_from("<ff", raw, index * 28 + 4)
            keys.append((round(time, 3), round(value, 3)))
    return {"name": name, "keys": keys}


def modifier_data(client, pid, base, response, class_name, current_block):
    sizes = {"FortPhysicsCollisionDamageResponse_DeltaVelocity": 0x110, "FortPhysicsCollisionDamageResponse_MassDeltaVelocity": 0x100, "FortPhysicsCollisionDamageResponse_Velocity": 0x118}
    if class_name not in sizes: return []
    data, count, capacity = struct.unpack("<Qii", client.read_memory(pid, response + 0x48, 16))
    if count < 0 or count > 16 or count > capacity: raise ValueError(f"invalid modifier array at 0x{response:x}")
    if count and not probe.pointer(data): raise ValueError(f"invalid modifier pointer at 0x{response:x}")
    result = []
    for index in range(count):
        address = data + index * sizes[class_name]
        source_id, target_id = struct.unpack("<II", client.read_memory(pid, address, 8))
        source = probe.name(client, pid, base, source_id, current_block) if source_id else "None"
        target = probe.name(client, pid, base, target_id, current_block) if target_id else "None"
        flags = client.read_memory(pid, address + 0x98, 3)
        item = {"source": source, "target": target, "probe_damage": bool(flags[0]), "block_other": bool(flags[1]), "telemetry": bool(flags[2])}
        if class_name == "FortPhysicsCollisionDamageResponse_MassDeltaVelocity":
            item["delta_for_max_raw"] = round(struct.unpack("<f", client.read_memory(pid, address + 0xA0, 4))[0], 3)
            item["min_relative_raw"] = round(struct.unpack("<f", client.read_memory(pid, address + 0xC8, 4))[0], 3)
            delta_row_id = probe.read_u32(client, pid, address + 0xB0)
            min_row_id = probe.read_u32(client, pid, address + 0xD8)
            delta_registry_id = probe.read_u32(client, pid, address + 0xB8)
            min_registry_id = probe.read_u32(client, pid, address + 0xE0)
            item["delta_for_max_curve"] = (hex(probe.read_u64(client, pid, address + 0xA8)), probe.name(client, pid, base, delta_row_id, current_block) if delta_row_id else "None")
            item["min_relative_curve"] = (hex(probe.read_u64(client, pid, address + 0xD0)), probe.name(client, pid, base, min_row_id, current_block) if min_row_id else "None")
            item["delta_registry"] = probe.name(client, pid, base, delta_registry_id, current_block) if delta_registry_id else "None"
            item["min_registry"] = probe.name(client, pid, base, min_registry_id, current_block) if min_registry_id else "None"
            mass_curve = probe.read_u64(client, pid, address + 0xF0)
            item["mass_curve"] = hex(mass_curve)
            item["mass_curve_details"] = curve_details(client, pid, base, mass_curve, current_block)
        result.append(item)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--pid", type=int, required=True)
    args = parser.parse_args()
    with DebugClient(args.host, timeout=4) as client:
        info = client.process_info(args.pid)
        foreground = client.foreground_app()
        if info["titleid"] != "CUSA07022" or foreground["pid"] != args.pid or foreground["version"] != "05.28": raise ValueError("unexpected foreground title or build")
        executable = [entry for entry in client.maps(args.pid) if entry[4] == "executable" and entry[3] & 4]
        if len(executable) != 1: raise ValueError("ambiguous title executable")
        base = executable[0][0]
        chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", client.read_memory(args.pid, base + probe.G_OBJECTS, 24))
        if not probe.pointer(chunks) or count <= max(RESPONSE_INDICES) or count > capacity or chunk_count < 1 or chunk_count > chunk_capacity: raise ValueError("invalid object array")
        current_block = probe.read_u32(client, args.pid, base + probe.G_NAMES)
        engine = probe.read_u64(client, args.pid, base + probe.G_ENGINE)
        viewport = probe.read_u64(client, args.pid, engine + 0xB70)
        world = probe.read_u64(client, args.pid, viewport + 0x70)
        if not probe.pointer(world): raise ValueError("foreground world is unavailable")
        live_handler = probe.read_u64(client, args.pid, world + 0x60)
        if probe.pointer(live_handler):
            live_class = probe.class_chain(client, args.pid, base, live_handler, current_block)[0]
            print(f"world=0x{world:x} live_handler=0x{live_handler:x} class={live_class}")
            live_responses = pointer_array(client, args.pid, live_handler + 0x50, 32) if "FortPhysicsCollisionHandler" in probe.class_chain(client, args.pid, base, live_handler, current_block) else []
            print(f"live_responses={[hex(address) for address in live_responses]}")
            for response in live_responses:
                response_class = probe.class_chain(client, args.pid, base, response, current_block)[0]
                enabled = client.read_memory(args.pid, response + 0x28, 2)
                print(f"live_response=0x{response:x} class={response_class} server={bool(enabled[0])} client={bool(enabled[1])}")
        else:
            print(f"world=0x{world:x} live_handler=none")
        handler, name, class_name = object_details(client, args.pid, base, chunks, count, current_block, HANDLER_INDEX)
        if name != "Default__BP_PhysicsCollisionHandler_C" or class_name != "BP_PhysicsCollisionHandler_C": raise ValueError(f"handler index changed identity: {class_name}.{name}")
        print(f"handler={name} address=0x{handler:x}")
        selected = pointer_array(client, args.pid, handler + 0x50, 32)
        print(f"handler_responses={[hex(address) for address in selected]}")
        for index in RESPONSE_INDICES:
            address, name, class_name = object_details(client, args.pid, base, chunks, count, current_block, index)
            owner = probe.read_u64(client, args.pid, address + 0x20)
            if owner == handler and "DamageResponse" in class_name:
                enabled = client.read_memory(args.pid, address + 0x28, 2)
                priority = struct.unpack("<i", client.read_memory(args.pid, address + 0x2C, 4))[0]
                filters = pointer_array(client, args.pid, address + 0x38, 16)
                print(f"response index=0x{index:x} class={class_name} address=0x{address:x} selected={address in selected} server={bool(enabled[0])} client={bool(enabled[1])} priority={priority} filters={[hex(value) for value in filters]}")
                print(f"modifiers index=0x{index:x} data={modifier_data(client, args.pid, base, address, class_name, current_block)}")
            elif "DamageFilter" in class_name:
                both_ways = bool(client.read_memory(args.pid, address + 0x28, 1)[0])
                tags = None
                if class_name == "FortCollisionDamageFilter_ByTag":
                    source_id, target_id = struct.unpack("<II", client.read_memory(args.pid, address + 0x2C, 8))
                    tags = {"source": probe.name(client, args.pid, base, source_id, current_block) if source_id else "None", "target": probe.name(client, args.pid, base, target_id, current_block) if target_id else "None"}
                print(f"filter index=0x{index:x} class={class_name} address=0x{address:x} both_ways={both_ways} tags={tags}")


if __name__ == "__main__": main()
