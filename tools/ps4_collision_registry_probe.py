#!/usr/bin/env python3
"""Read the live collision registry and its curve-table source without writes."""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ps4_velocity_function_probe as probe
from ps4_vehicle_collision_response_probe import object_details, pointer_array

sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
from ps4ctl.debug import DebugClient


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--pid", type=int, required=True)
    args = parser.parse_args()
    with DebugClient(args.host, timeout=5) as client:
        info = client.process_info(args.pid)
        foreground = client.foreground_app()
        if info["titleid"] != "CUSA07022" or foreground["pid"] != args.pid or foreground["version"] != "05.28": raise ValueError("unexpected foreground title or build")
        executable = [entry for entry in client.maps(args.pid) if entry[4] == "executable" and entry[3] & 4]
        if len(executable) != 1: raise ValueError("ambiguous title executable")
        base = executable[0][0]
        chunks, count, capacity, chunk_count, chunk_capacity = struct.unpack("<Qiiii", client.read_memory(args.pid, base + probe.G_OBJECTS, 24))
        if not probe.pointer(chunks) or count <= 0x2F5D1 or count > capacity or chunk_count < 1 or chunk_count > chunk_capacity: raise ValueError("invalid object array")
        current_block = probe.read_u32(client, args.pid, base + probe.G_NAMES)
        registry, name, class_name = object_details(client, args.pid, base, chunks, count, current_block, 0x2F5CF)
        if name != "FortPhysicsCollisionRegistry" or class_name != "FortDataRegistry": raise ValueError(f"registry identity changed: {class_name}.{name}")
        print(f"registry=0x{registry:x} type={probe.name(client, args.pid, base, probe.read_u32(client, args.pid, registry + 0x28), current_block)}")
        for offset in (0x38, 0x48):
            sources = pointer_array(client, args.pid, registry + offset, 64)
            print(f"sources+0x{offset:x}={[hex(value) for value in sources]}")
        source, name, class_name = object_details(client, args.pid, base, chunks, count, current_block, 0x2F5D1)
        if class_name != "DataRegistrySource_CurveTable": raise ValueError(f"source identity changed: {class_name}.{name}")
        print(f"source=0x{source:x} name={name}")
        source_bytes = client.read_memory(args.pid, source + 0x28, 0x70)
        for offset in range(0, len(source_bytes), 16): print(f"source+0x{0x28 + offset:x}={source_bytes[offset:offset + 16].hex(' ')}")
        for offset in (0x60, 0x68):
            table = probe.read_u64(client, args.pid, source + offset)
            if not probe.pointer(table): continue
            name_id = probe.read_u32(client, args.pid, table + 0x18)
            table_name = probe.name(client, args.pid, base, name_id, current_block)
            classes = probe.class_chain(client, args.pid, base, table, current_block)
            print(f"table+0x{offset:x}=0x{table:x} name={table_name} classes={classes}")
            map_data, row_count, row_capacity = struct.unpack("<Qii", client.read_memory(args.pid, table + 0x30, 16))
            if not probe.pointer(map_data) or row_count < 1 or row_count > 1024 or row_count > row_capacity: raise ValueError("invalid collision curve table row map")
            print(f"rows={row_count}")
            rows = client.read_memory(args.pid, map_data, row_count * 16)
            for index in range(row_count):
                name_id = struct.unpack_from("<I", rows, index * 16)[0]
                curve = struct.unpack_from("<Q", rows, index * 16 + 8)[0]
                name = probe.name(client, args.pid, base, name_id, current_block)
                if not any(part in name for part in ("Vehicle", "Building", "Cannon", "PhysicsObject")): continue
                if not probe.pointer(curve): raise ValueError(f"invalid curve pointer for {name}")
                curve_bytes = client.read_memory(args.pid, curve, 0x40)
                default = struct.unpack_from("<f", curve_bytes, 0x28)[0]
                keys_data, key_count, key_capacity = struct.unpack_from("<Qii", curve_bytes, 0x30)
                if key_count < 0 or key_count > 64 or key_count > key_capacity: raise ValueError(f"invalid curve keys for {name}")
                keys = []
                if key_count:
                    if not probe.pointer(keys_data): raise ValueError(f"invalid key pointer for {name}")
                    key_bytes = client.read_memory(args.pid, keys_data, key_count * 8)
                    keys = [tuple(round(value, 4) for value in struct.unpack_from("<ff", key_bytes, key * 8)) for key in range(key_count)]
                default_text = "unset" if default > 1e30 else f"{default:.4f}"
                print(f"row={name} default={default_text} keys={keys}")
            break


if __name__ == "__main__": main()
