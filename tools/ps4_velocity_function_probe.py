#!/usr/bin/env python3
"""Read-only check of the current target velocity UFunction candidate."""

import argparse
import struct
import sys
from pathlib import Path


G_OBJECTS = 0x152ADFC0
G_NAMES = 0x1525DAC8
G_ENGINE = 0x1533DF48
FUNCTION_INDEX_HINT = 0x1E13C


def pointer(value):
    return 0x10000 <= value <= 0x7FFFFFFFFFFF and value & 7 == 0


def read(client, pid, address, size):
    return client.read_memory(pid, address, size)


def read_u64(client, pid, address):
    return struct.unpack("<Q", read(client, pid, address, 8))[0]


def read_u32(client, pid, address):
    return struct.unpack("<I", read(client, pid, address, 4))[0]


def name(client, pid, image_base, index, current_block):
    if index >> 16 > current_block: raise ValueError("name block is out of range")
    block = read_u64(client, pid, image_base + G_NAMES + 8 + (index >> 16) * 8)
    if not pointer(block): raise ValueError("name block pointer is invalid")
    entry = block + (index & 0xFFFF) * 2
    header = struct.unpack("<H", read(client, pid, entry, 2))[0]
    length = header >> 6
    if header & 1 or length > 255: raise ValueError("name is wide or too long")
    return read(client, pid, entry + 2, length).decode("ascii")


def class_chain(client, pid, image_base, object_address, current_block):
    klass = read_u64(client, pid, object_address + 0x10)
    names = []
    for _ in range(12):
        if not pointer(klass): break
        names.append(name(client, pid, image_base, read_u32(client, pid, klass + 0x18), current_block))
        klass = read_u64(client, pid, klass + 0x40)
    return names


def vehicle_root(client, pid, image_base):
    engine = read_u64(client, pid, image_base + G_ENGINE)
    if not pointer(engine): return 0
    viewport = read_u64(client, pid, engine + 0xB70)
    if not pointer(viewport): return 0
    world = read_u64(client, pid, viewport + 0x70)
    if not pointer(world): return 0
    game_instance = read_u64(client, pid, world + 0x220)
    if not pointer(game_instance): return 0
    players = read_u64(client, pid, game_instance + 0x38)
    if not pointer(players): return 0
    local_player = read_u64(client, pid, players)
    if not pointer(local_player): return 0
    controller = read_u64(client, pid, local_player + 0x30)
    if not pointer(controller): return 0
    pawn = read_u64(client, pid, controller + 0x310)
    if not pointer(pawn): return 0
    vehicle = read_u64(client, pid, pawn + 0x2CF0)
    if not pointer(vehicle): return 0
    root = read_u64(client, pid, vehicle + 0x1B0)
    return root if pointer(root) else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--pid", type=int, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
    from ps4ctl.debug import DebugClient

    with DebugClient(args.host) as client:
        info = client.process_info(args.pid)
        if info["titleid"] != "CUSA07022" or info["contentid"] != "UP1477-CUSA07022_00-FORTNITETESTING1": raise ValueError("unexpected title")
        executable_maps = [entry for entry in client.maps(args.pid) if entry[4] == "executable" and entry[3] & 4]
        if len(executable_maps) != 1: raise ValueError("ambiguous executable mapping")
        image_base = executable_maps[0][0]
        chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", read(client, args.pid, image_base + G_OBJECTS, 24))
        if not pointer(chunks) or count <= FUNCTION_INDEX_HINT or count > capacity or chunk_count <= FUNCTION_INDEX_HINT // 65536 or chunk_count > chunk_capacity: raise ValueError("invalid object array")
        current_block, cursor = struct.unpack("<II", read(client, args.pid, image_base + G_NAMES, 8))
        chunk = read_u64(client, args.pid, chunks + (FUNCTION_INDEX_HINT // 65536) * 8)
        if not pointer(chunk): raise ValueError("invalid object chunk")
        item = read(client, args.pid, chunk + (FUNCTION_INDEX_HINT % 65536) * 24, 24)
        packed, low = struct.unpack_from("<QI", item)
        if packed & 0x1020000000000000: raise ValueError("candidate object is not resident")
        object_address = ((packed & 0x3FFF00000000) | low) << 3
        if not pointer(object_address): raise ValueError("candidate object pointer is invalid")
        object_name = name(client, args.pid, image_base, read_u32(client, args.pid, object_address + 0x18), current_block)
        owner = read_u64(client, args.pid, object_address + 0x20)
        if not pointer(owner): raise ValueError("candidate owner is invalid")
        owner_name = name(client, args.pid, image_base, read_u32(client, args.pid, owner + 0x18), current_block)
        span = read_u32(client, args.pid, object_address + 0x58)
        class_names = class_chain(client, args.pid, image_base, object_address, current_block)
        valid = object_name == "SetPhysicsLinearVelocity" and owner_name == "PrimitiveComponent" and span == 0x20 and "Function" in class_names
        print(f"pid={args.pid} gobjects_count={count} index=0x{FUNCTION_INDEX_HINT:x} name={object_name} owner={owner_name} span=0x{span:x} classes={','.join(class_names)} valid={valid}")
        root = vehicle_root(client, args.pid, image_base)
        print(f"associated_vehicle_root={'yes' if root else 'no'}" + (f" root_classes={','.join(class_chain(client, args.pid, image_base, root, current_block))}" if root else ""))
        if not valid: raise SystemExit(2)


if __name__ == "__main__": main()
