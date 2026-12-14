#!/usr/bin/env python3
"""Record cannon health, physics hits, and collision response without writing game memory."""

import argparse
import json
import math
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ps4_velocity_function_probe as probe

sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
from ps4ctl.debug import DebugClient


def read_u64(client, pid, address):
    return struct.unpack("<Q", client.read_memory(pid, address, 8))[0]


def read_f32(client, pid, address):
    return struct.unpack("<f", client.read_memory(pid, address, 4))[0]


def resolve_weak_object(client, pid, image_base, index, serial):
    if index < 0 or serial <= 0: return 0
    chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", client.read_memory(pid, image_base + probe.G_OBJECTS, 24))
    if not probe.pointer(chunks) or index >= count or count > capacity or chunk_count <= index // 65536 or chunk_count > chunk_capacity: return 0
    chunk = read_u64(client, pid, chunks + (index // 65536) * 8)
    if not probe.pointer(chunk): return 0
    packed, low, actual_serial = struct.unpack_from("<QIi", client.read_memory(pid, chunk + (index % 65536) * 24, 16))
    if packed & 0x1020000000000000 or actual_serial != serial: return 0
    address = ((packed & 0x3FFF00000000) | low) << 3
    return address if probe.pointer(address) and struct.unpack("<i", client.read_memory(pid, address + 0x0C, 4))[0] == index else 0


def actor_detail(client, pid, image_base, actor, cannon_position, current_block):
    result = {"actor": hex(actor)}
    if not probe.pointer(actor): return result
    try:
        result["class"] = probe.class_chain(client, pid, image_base, actor, current_block)[0]
        result["name"] = probe.name(client, pid, image_base, struct.unpack("<I", client.read_memory(pid, actor + 0x18, 4))[0], current_block)
        root = read_u64(client, pid, actor + 0x1B0)
        if probe.pointer(root):
            position = struct.unpack("<ddd", client.read_memory(pid, root + 0x138, 24))
            if all(math.isfinite(value) for value in position): result["distance_m"] = round(math.dist(position, cannon_position) / 100.0, 2)
    except (OSError, ValueError, IndexError, struct.error) as error:
        result["read_error"] = str(error)
    return result


def recent_hit_actors(client, pid, image_base, vehicle, cannon_position):
    data, count, capacity = struct.unpack("<Qii", client.read_memory(pid, vehicle + 0x1358, 16))
    if count == 0: return []
    if not probe.pointer(data) or count < 0 or count > 16 or count > capacity: return []
    current_block = struct.unpack("<I", client.read_memory(pid, image_base + probe.G_NAMES, 4))[0]
    entries = client.read_memory(pid, data, count * 12)
    result = []
    for index, serial in struct.iter_unpack("<ii4x", entries):
        actor = resolve_weak_object(client, pid, image_base, index, serial)
        result.append(actor_detail(client, pid, image_base, actor, cannon_position, current_block))
    return result


def associated_cannon(client, pid, image_base):
    engine = read_u64(client, pid, image_base + probe.G_ENGINE)
    viewport = read_u64(client, pid, engine + 0xB70)
    world = read_u64(client, pid, viewport + 0x70)
    instance = read_u64(client, pid, world + 0x220)
    local = read_u64(client, pid, read_u64(client, pid, instance + 0x38))
    controller = read_u64(client, pid, local + 0x30)
    pawn = read_u64(client, pid, controller + 0x310)
    vehicle = read_u64(client, pid, pawn + 0x2CF0)
    if not probe.pointer(vehicle): raise ValueError("player has no current cannon association")
    classes = probe.class_chain(client, pid, image_base, vehicle, struct.unpack("<I", client.read_memory(pid, image_base + probe.G_NAMES, 4))[0])
    if "FortAthenaSKPushCannon" not in classes: raise ValueError(f"current vehicle association is not a cannon: {classes}")
    return vehicle


def sample(client, pid, vehicle, root, health_set, damage_component):
    current_root = read_u64(client, pid, vehicle + 0x1B0)
    if current_root != root: raise ValueError("cannon root changed")
    position = struct.unpack("<ddd", client.read_memory(pid, root + 0x138, 24))
    health = read_f32(client, pid, health_set + 0x54)
    speed = read_f32(client, pid, vehicle + 0xEC8)
    hit_time = read_f32(client, pid, damage_component + 0x118) if probe.pointer(damage_component) else None
    responses = tuple(client.read_memory(pid, root + 0x3E0, 8))
    coast = client.read_memory(pid, vehicle + 0x20C0, 12)
    if not all(math.isfinite(value) for value in (*position, health, speed)) or hit_time is not None and not math.isfinite(hit_time): raise ValueError("nonfinite cannon sample")
    return {"health": round(health, 3), "cached_speed": round(speed, 3), "last_hit_time": round(hit_time, 4) if hit_time is not None else None, "position_cm": [round(value, 1) for value in position], "responses_0_7": responses, "collision_enabled": client.read_memory(pid, root + 0x397, 1)[0], "coasting_or_dismounting": bool(coast[2]), "physics_coast_state": coast[9], "anim_coast_state": coast[11]}


def damage_context(client, pid, image_base, vehicle, cannon_position):
    try:
        index, serial = struct.unpack("<ii", client.read_memory(pid, vehicle + 0x750, 8))
        instigator = resolve_weak_object(client, pid, image_base, index, serial)
        current_block = struct.unpack("<I", client.read_memory(pid, image_base + probe.G_NAMES, 4))[0]
        return {"last_damaged_time": round(read_f32(client, pid, vehicle + 0x10C0), 4), "impact_instigator": hex(read_u64(client, pid, vehicle + 0x17F8)), "last_damage_instigator": actor_detail(client, pid, image_base, instigator, cannon_position, current_block) if instigator else None, "recent_hit_actors": recent_hit_actors(client, pid, image_base, vehicle, cannon_position), "network_state": vehicle_network_state(client, pid, vehicle, read_u64(client, pid, vehicle + 0x1780))}
    except Exception as error:
        return {"read_error": str(error)}


def vehicle_network_state(client, pid, vehicle, health_set):
    actor_flags = client.read_memory(pid, vehicle + 0x58, 3)
    falling_flags = client.read_memory(pid, vehicle + 0x851, 2)
    return {"role": client.read_memory(pid, vehicle + 0x164, 1)[0], "remote_role": client.read_memory(pid, vehicle + 0x60, 1)[0], "replicate_movement": bool(actor_flags[0] & 0x10), "can_be_damaged": bool(actor_flags[2] & 0x04), "ignore_all_falling_damage": bool(falling_flags[0] & 0x80), "ignore_next_falling_damage": bool(falling_flags[1] & 0x01), "damage_resistance": round(read_f32(client, pid, health_set + 0x1BC), 4)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--duration", type=float, default=30.0)
    parser.add_argument("--interval-ms", type=float, default=100.0)
    parser.add_argument("--wait-cannon-seconds", type=float, default=0.0)
    parser.add_argument("--output", type=Path, default=Path("/tmp/ps4-cannon-damage.jsonl"))
    args = parser.parse_args()
    if not 0.1 <= args.duration <= 120.0 or not 10.0 <= args.interval_ms <= 1000.0 or not 0.0 <= args.wait_cannon_seconds <= 600.0: parser.error("duration must be 0.1-120 s, interval 10-1000 ms, and cannon wait 0-600 s")
    with DebugClient(args.host, timeout=4) as client:
        info = client.process_info(args.pid)
        foreground = client.foreground_app()
        if info["titleid"] != "CUSA07022" or foreground["pid"] != args.pid or foreground["version"] != "05.28": raise ValueError("unexpected foreground target process or build")
        maps = [entry for entry in client.maps(args.pid) if entry[4] == "executable" and entry[3] & 4]
        if len(maps) != 1: raise ValueError("ambiguous title executable")
        cannon_deadline = time.monotonic() + args.wait_cannon_seconds
        while True:
            try:
                vehicle = associated_cannon(client, args.pid, maps[0][0])
                root = read_u64(client, args.pid, vehicle + 0x1B0)
                health_set = read_u64(client, args.pid, vehicle + 0x1780)
                damage_component = read_u64(client, args.pid, vehicle + 0x1328)
                if not all(probe.pointer(value) for value in (root, health_set)): raise ValueError(f"cannon root or health unavailable: root={hex(root)} health={hex(health_set)}")
                break
            except (ValueError, OSError, struct.error):
                if time.monotonic() >= cannon_deadline: raise
                time.sleep(2.0)
        config = read_u64(client, args.pid, vehicle + 0x1B38)
        config_values = {}
        if probe.pointer(config):
            for name, offset in (("min_speed_to_damage", 0x344), ("max_speed_to_damage", 0x348), ("min_speed_damage", 0x34C), ("max_speed_damage", 0x350), ("min_speed_damage_no_player", 0x354), ("max_speed_damage_no_player", 0x358), ("min_impact_to_deal_damage_kmh", 0x380), ("max_impact_damage", 0x384), ("impact_damage_per_impulse", 0x388), ("min_vehicle_damage_speed_kmh", 0x948), ("max_vehicle_damage_speed_kmh", 0x94C)):
                value = read_f32(client, args.pid, config + offset)
                if math.isfinite(value): config_values[name] = round(value, 3)
            config_values["driver_can_damage_vehicle"] = bool(client.read_memory(args.pid, config + 0x6C9, 1)[0])
            config_values["allow_self_damage_driverless"] = bool(client.read_memory(args.pid, config + 0x760, 1)[0])
        print(f"ARMED: cannon {hex(vehicle)}, recording for {args.duration:.0f} s", flush=True)
        deadline = time.monotonic() + args.duration
        interval = args.interval_ms / 1000.0
        with args.output.open("w", encoding="utf-8") as output:
            header = {"kind": "start", "pid": args.pid, "vehicle": hex(vehicle), "collision_damage_component": hex(damage_component), "config": config_values, "network_state": vehicle_network_state(client, args.pid, vehicle, health_set), "interval_ms": args.interval_ms}
            output.write(json.dumps(header) + "\n")
            previous = None
            count = 0
            while time.monotonic() < deadline:
                start = time.monotonic()
                result = sample(client, args.pid, vehicle, root, health_set, damage_component)
                result.update(kind="sample", elapsed_ms=round((start - (deadline - args.duration)) * 1000, 1))
                if previous and result["health"] < previous["health"]: result["damage_context"] = damage_context(client, args.pid, maps[0][0], vehicle, result["position_cm"])
                output.write(json.dumps(result) + "\n")
                if previous and (result["health"] != previous["health"] or result["last_hit_time"] != previous["last_hit_time"]):
                    print(f"{result['elapsed_ms']:.0f} ms health {previous['health']} -> {result['health']}, hit time {previous['last_hit_time']} -> {result['last_hit_time']}", flush=True)
                previous = result
                count += 1
                output.flush()
                time.sleep(max(0.0, interval - (time.monotonic() - start)))
    print(f"Recorded {count} read-only samples to {args.output}")


if __name__ == "__main__":
    try: main()
    except ValueError as error: raise SystemExit(f"ps4_cannon_damage_probe: {error}")
