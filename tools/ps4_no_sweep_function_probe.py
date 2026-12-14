#!/usr/bin/env python3
"""Read-only live identity check for the no-sweep SceneComponent function."""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ps4_velocity_function_probe as probe

sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
from ps4ctl.debug import DebugClient


def inspect(client, pid, base, index, current_block):
    chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", client.read_memory(pid, base + probe.G_OBJECTS, 24))
    if not probe.pointer(chunks) or count <= index or count > capacity or chunk_count <= index // 65536 or chunk_count > chunk_capacity: raise ValueError("invalid object array")
    chunk = probe.read_u64(client, pid, chunks + (index // 65536) * 8)
    packed, low = struct.unpack_from("<QI", client.read_memory(pid, chunk + (index % 65536) * 24, 12))
    if packed & 0x1020000000000000: raise ValueError("candidate object is not resident")
    address = ((packed & 0x3FFF00000000) | low) << 3
    if not probe.pointer(address): raise ValueError("candidate pointer invalid")
    name = probe.name(client, pid, base, probe.read_u32(client, pid, address + 0x18), current_block)
    owner = probe.read_u64(client, pid, address + 0x20)
    owner_name = probe.name(client, pid, base, probe.read_u32(client, pid, owner + 0x18), current_block) if probe.pointer(owner) else "INVALID"
    span = probe.read_u32(client, pid, address + 0x58)
    classes = probe.class_chain(client, pid, base, address, current_block)
    print(f"index=0x{index:x} address=0x{address:x} owner={owner_name} name={name} span=0x{span:x} classes={','.join(classes)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--pid", type=int, required=True)
    args = parser.parse_args()
    with DebugClient(args.host, timeout=4) as client:
        info = client.process_info(args.pid)
        if info["titleid"] != "CUSA07022": raise ValueError("unexpected title")
        maps = [entry for entry in client.maps(args.pid) if entry[4] == "executable" and entry[3] & 4]
        if len(maps) != 1: raise ValueError("ambiguous executable")
        base = maps[0][0]
        chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", client.read_memory(args.pid, base + probe.G_OBJECTS, 24))
        print(f"gobjects_count={count} capacity={capacity} chunks={chunk_count}/{chunk_capacity} valid={probe.pointer(chunks)}")
        current_block = probe.read_u32(client, args.pid, base + probe.G_NAMES)
        print(f"name_pool_block={current_block} none={probe.name(client, args.pid, base, 0, current_block)}")
        inspect(client, args.pid, base, 0x1A7C, current_block)
        inspect(client, args.pid, base, 0x199A, current_block)
        inspect(client, args.pid, base, 0x19CD, current_block)
        root = probe.vehicle_root(client, args.pid, base)
        print(f"associated_vehicle_root=0x{root:x}" + (f" classes={','.join(probe.class_chain(client, args.pid, base, root, current_block))}" if root else ""))
        engine = probe.read_u64(client, args.pid, base + probe.G_ENGINE)
        viewport = probe.read_u64(client, args.pid, engine + 0xB70)
        world = probe.read_u64(client, args.pid, viewport + 0x70)
        instance = probe.read_u64(client, args.pid, world + 0x220)
        local = probe.read_u64(client, args.pid, probe.read_u64(client, args.pid, instance + 0x38))
        controller = probe.read_u64(client, args.pid, local + 0x30)
        pawn = probe.read_u64(client, args.pid, controller + 0x310)
        vehicle = probe.read_u64(client, args.pid, pawn + 0x2CF0)
        print(f"controller=0x{controller:x} classes={','.join(probe.class_chain(client, args.pid, base, controller, current_block))}")
        print(f"pawn=0x{pawn:x} vehicle=0x{vehicle:x}" + (f" vehicle_classes={','.join(probe.class_chain(client, args.pid, base, vehicle, current_block))}" if probe.pointer(vehicle) else ""))


if __name__ == "__main__": main()
