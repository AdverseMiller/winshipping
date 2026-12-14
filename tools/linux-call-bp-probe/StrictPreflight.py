"""Validate the 2026-12-13 portal getter target through the read-only memory driver."""

import array
import ctypes
import fcntl
import os
import struct
import sys

PID = 4155962
BASE = 0x140000000
ENGINE_RVA = 0x1BDD1CC8
NAME_TABLE_RVA = 0x1BC84D28
PORTAL = 0x7FFA7E293C00
GETTER = 0x1573CF7C0
GETTER_THUNK = 0x14415FB94
GETTER_OWNER = 0x1573E4640
TICK = 0x1445A0DD0
WRAPPER = 0x149658902
SPIN = 0x140107E2E
BIND = 0x40045740
READ = 0x40185741


class Span(ctypes.Structure):
    _fields_ = [('address', ctypes.c_uint64), ('offset', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class Batch(ctypes.Structure):
    _fields_ = [('spans', ctypes.c_uint64), ('data', ctypes.c_uint64), ('count', ctypes.c_uint32), ('size', ctypes.c_uint32)]


fd = os.open('/dev/winshipping_mem', os.O_RDONLY | os.O_CLOEXEC)
fcntl.ioctl(fd, BIND, array.array('i', [PID]), True)


def read(address, size):
    span = Span(address, 0, size)
    buffer = ctypes.create_string_buffer(size)
    request = Batch(ctypes.addressof(span), ctypes.addressof(buffer), 1, size)
    fcntl.ioctl(fd, READ, bytearray(ctypes.string_at(ctypes.addressof(request), ctypes.sizeof(request))), True)
    return buffer.raw


def u64(address):
    return struct.unpack('<Q', read(address, 8))[0]


def u32(address):
    return struct.unpack('<I', read(address, 4))[0]


def require(actual, expected, label):
    if actual != expected:
        raise RuntimeError(f'{label}: expected {expected!r}, got {actual!r}')


with open(f'/proc/{PID}/comm', encoding='ascii') as source:
    require(source.read().strip(), 'GameThread', 'target thread')

engine = u64(BASE + ENGINE_RVA)
viewport = u64(engine + 0xB70)
world = u64(viewport + 0x78)
game_instance = u64(world + 0x248)
if not game_instance:
    raise RuntimeError('current world has no GameInstance')
manager = u64(game_instance + 0xF0)
if not manager:
    raise RuntimeError('current GameInstance has no TimerManager')
require(u64(manager + 0xA0), game_instance, 'TimerManager owner')
print(f'current_manager={manager:#x}')
if len(sys.argv) > 2:
    raise RuntimeError('usage: StrictPreflight.py [EXPECTED_MANAGER]')
if len(sys.argv) == 2:
    require(manager, int(sys.argv[1], 0), 'current TimerManager')
root = u64(PORTAL + 0x1B0)
vtable = u64(PORTAL)
require(u64(vtable + 0x70), WRAPPER, 'portal ProcessEvent virtual')
require(root, 0x7FF7FE3A9600, 'portal root')
require(struct.unpack('<ddd', read(root + 0x168, 24)), (1.0, 1.0, 1.0), 'relative scale')
require(struct.unpack('<ddd', read(root + 0x220, 24)), (1.0, 1.0, 1.0), 'world scale')
require(u64(GETTER + 0x10), GETTER_OWNER, 'getter owner')
name_index = ((u32(GETTER + 0x18) - 0x02427223) * 0x6CAA3117) & 0xFFFFFFFF
name_block = u64(BASE + NAME_TABLE_RVA + (name_index >> 16) * 8)
name_entry = name_block + (name_index & 0xFFFF) * 2
name_length = ((struct.unpack('<H', read(name_entry, 2))[0] >> 1) & 1023) ^ 0x2AD
require(name_length, 15, 'getter name length')
name_encoded = read(name_entry + 2, name_length)
name_key15 = bytes.fromhex('44f7f0a7abdb4661194616784f4fde')
name_decoded = bytes(((name_encoded[index] - name_key15[index]) * 21) & 255 for index in range(name_length))[::-1]
require(name_decoded, b'GetActorScale3D', 'getter name')
param_size = (u32(GETTER + 0xC0) * 0x721B + 0xEC92) & 0xFFFF
require(param_size, 0x18, 'getter parameter size')
require(u64(GETTER + 0xE0), GETTER_THUNK, 'getter native thunk')
require(read(TICK, 4), bytes.fromhex('41574156'), 'Tick entry bytes')
require(read(WRAPPER, 4), bytes.fromhex('5657f682'), 'ProcessEvent wrapper bytes')
require(read(SPIN, 2), bytes.fromhex('ebfe'), 'return bytes')

with open(f'/proc/{PID}/maps', encoding='ascii') as source:
    mappings = []
    for line in source:
        interval, permissions, *_ = line.split()
        low, high = (int(item, 16) for item in interval.split('-'))
        mappings.append((low, high, permissions))


def permission(address):
    for low, high, permissions in mappings:
        if low <= address < high:
            return permissions
    raise RuntimeError(f'no mapping for {address:#x}')


for label, address in [('Tick', TICK), ('wrapper', WRAPPER), ('return', SPIN), ('getter thunk', GETTER_THUNK)]:
    rights = permission(address)
    if 'r' not in rights or 'x' not in rights or 'w' in rights:
        raise RuntimeError(f'{label}: unexpected mapping {rights} at {address:#x}')

rights = permission(manager)
if 'r' not in rights or 'w' not in rights or 'x' in rights:
    raise RuntimeError(f'TimerManager: unexpected mapping {rights} at {manager:#x}')

print(f'pid={PID} engine={engine:#x} viewport={viewport:#x} world={world:#x} manager={manager:#x} portal={PORTAL:#x} root={root:#x} wrapper={WRAPPER:#x} getter={GETTER:#x} thunk={GETTER_THUNK:#x}')
os.close(fd)
