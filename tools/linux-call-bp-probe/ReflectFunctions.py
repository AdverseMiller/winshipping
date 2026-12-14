#!/usr/bin/env python3
"""List selected 44.00 Actor UFunctions through read-only live reflection data."""

import argparse
import array
import ctypes
import fcntl
import os
import struct


BIND = 0x40045740
READ = 0x40185741
NAME_TABLE_RVA = 0x1BC84D28
KEY15 = bytes.fromhex('44f7f0a7abdb4661194616784f4fde')


class Span(ctypes.Structure):
    _fields_ = [('address', ctypes.c_uint64), ('offset', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class Batch(ctypes.Structure):
    _fields_ = [('spans', ctypes.c_uint64), ('data', ctypes.c_uint64), ('count', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class Reader:
    def __init__(self, pid):
        self.fd = os.open('/dev/winshipping_mem', os.O_RDONLY | os.O_CLOEXEC)
        fcntl.ioctl(self.fd, BIND, array.array('i', [pid]), True)

    def read(self, address, size):
        span = Span(address, 0, size)
        buffer = ctypes.create_string_buffer(size)
        request = Batch(ctypes.addressof(span), ctypes.addressof(buffer), 1, size)
        fcntl.ioctl(self.fd, READ, bytearray(ctypes.string_at(ctypes.addressof(request), ctypes.sizeof(request))), True)
        return buffer.raw

    def u64(self, address):
        return struct.unpack('<Q', self.read(address, 8))[0]

    def close(self):
        os.close(self.fd)


def name15(reader, table, encoded):
    index = ((encoded - 0x02427223) * 0x6CAA3117) & 0xFFFFFFFF
    block = reader.u64(table + (index >> 16) * 8)
    entry = block + (index & 0xFFFF) * 2
    header = struct.unpack('<H', reader.read(entry, 2))[0]
    length = ((header >> 1) & 1023) ^ 0x2AD
    if length != 15 or header & 1: return None
    raw = reader.read(entry + 2, length)
    decoded = bytes(((raw[position] - KEY15[position]) * 21) & 255 for position in range(length))[::-1]
    return decoded.decode('ascii') if all(32 <= value < 127 for value in decoded) else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('image_base', type=lambda value: int(value, 0))
    parser.add_argument('class_address', type=lambda value: int(value, 0))
    parser.add_argument('--limit', type=int, default=4096)
    args = parser.parse_args()
    if args.pid <= 0 or args.limit <= 0 or args.limit > 65536: parser.error('invalid pid or limit')
    reader = Reader(args.pid)
    try:
        table = args.image_base + NAME_TABLE_RVA
        field = reader.u64(args.class_address + 0x48)
        visited = set()
        count = 0
        while field and field not in visited and count < args.limit:
            visited.add(field)
            data = reader.read(field, 0xE8)
            owner = struct.unpack_from('<Q', data, 0x10)[0]
            encoded = struct.unpack_from('<I', data, 0x18)[0]
            next_field = struct.unpack_from('<Q', data, 0x28)[0]
            if owner == args.class_address:
                name = name15(reader, table, encoded)
                if name:
                    raw_size = struct.unpack_from('<I', data, 0xC0)[0]
                    size = (raw_size * 0x721B + 0xEC92) & 0xFFFF
                    native = struct.unpack_from('<Q', data, 0xE0)[0]
                    print(f'{name} field={field:#x} encoded={encoded:#x} parms={size:#x} native={native:#x}')
            field = next_field
            count += 1
        print(f'visited={count} stopped={field:#x}')
    finally:
        reader.close()


if __name__ == '__main__': main()
