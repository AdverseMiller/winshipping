#!/usr/bin/env python3
"""Resolve a local controller getter call through read-only game memory."""

import argparse
import array
import ctypes
import fcntl
import json
import math
import os
import struct
import sys
import time


BIND = 0x40045740
READ = 0x40185741
ENGINE_RVA = 0x1BDD1CC8
NAME_TABLE_RVA = 0x1BC84D28
ACTOR_CLASS_RVA = 0x173E4640
FUNCTION_CLASS_RVA = 0x17244870
TICK_RVA = 0x45A0DD0
SAFE_END_RVA = 0x45A1500
SPIN_RVA = 0x107E2E
WRAPPER_RVA = 0x9658902
NAME_KEY_15 = bytes.fromhex('44f7f0a7abdb4661194616784f4fde')
FUNCTIONS = {
    'scale': {'rva': 0x173CF7C0, 'name': b'GetActorScale3D', 'size': 24, 'thunk_rva': 0x415FB94, 'properties': ((0x173CF750, 24, 0, 0x1725FE40),)},
    'dot': {'rva': 0x173D0E90, 'name': b'GetDotProductTo', 'size': 12, 'thunk_rva': 0xC72339A, 'encoded_name': 0x8DEB11EF, 'properties': ((0x173D0DB0, 8, 0, 0x1725FF00), (0x173D0E20, 4, 8, 0x1725FCC0))},
}


class Span(ctypes.Structure):
    _fields_ = [('address', ctypes.c_uint64), ('offset', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class Batch(ctypes.Structure):
    _fields_ = [('spans', ctypes.c_uint64), ('data', ctypes.c_uint64), ('count', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class Reader:
    def __init__(self, pid):
        self.fd = os.open('/dev/winshipping_mem', os.O_RDONLY | os.O_CLOEXEC)
        try:
            fcntl.ioctl(self.fd, BIND, array.array('i', [pid]), True)
        except Exception:
            os.close(self.fd)
            raise

    def __enter__(self):
        return self

    def __exit__(self, _type, _value, _traceback):
        os.close(self.fd)

    def read(self, address, size):
        span = Span(address, 0, size)
        data = ctypes.create_string_buffer(size)
        request = Batch(ctypes.addressof(span), ctypes.addressof(data), 1, size)
        fcntl.ioctl(self.fd, READ, bytearray(ctypes.string_at(ctypes.addressof(request), ctypes.sizeof(request))), True)
        return data.raw

    def u32(self, address):
        return struct.unpack('<I', self.read(address, 4))[0]

    def u64(self, address):
        return struct.unpack('<Q', self.read(address, 8))[0]


def require(condition, label):
    if not condition: raise RuntimeError(label)


def resolve_context(reader, base, local_index):
    engine = reader.u64(base + ENGINE_RVA)
    require(engine != 0, 'GEngine is unavailable')
    viewport = reader.u64(engine + 0xB70)
    require(viewport != 0, 'GameViewport is unavailable')
    world = reader.u64(viewport + 0x78)
    require(world != 0, 'UWorld is unavailable')
    game_instance = reader.u64(world + 0x248)
    require(game_instance != 0, 'OwningGameInstance is unavailable')
    timer_manager = reader.u64(game_instance + 0xF0)
    require(timer_manager != 0 and reader.u64(timer_manager + 0xA0) == game_instance, 'TimerManager owner does not match GameInstance')
    local_count = reader.u32(game_instance + 0x40)
    require(0 < local_count <= 4 and local_index < local_count, 'local player index is unavailable')
    local_array = reader.u64(game_instance + 0x38)
    require(local_array != 0, 'LocalPlayers data is unavailable')
    local_player = reader.u64(local_array + local_index * 8)
    require(local_player != 0, 'LocalPlayer is unavailable')
    controller = reader.u64(local_player + 0x30)
    require(controller != 0, 'PlayerController is unavailable')
    root = reader.u64(controller + 0x1B0)
    require(root != 0, 'PlayerController has no RootComponent')
    return {'engine': engine, 'viewport': viewport, 'world': world, 'game_instance': game_instance, 'timer_manager': timer_manager, 'local_player': local_player, 'controller': controller, 'root': root}


def timer_sample(reader, manager):
    data = reader.read(manager + 0x80, 0x20)
    clock = struct.unpack_from('<d', data, 0)[0]
    frame = struct.unpack_from('<Q', data, 0x18)[0]
    require(math.isfinite(clock) and clock > 0 and frame > 0, 'TimerManager clock or frame is invalid')
    return clock, frame


def getter_metadata(reader, base, function_kind):
    spec = FUNCTIONS[function_kind]
    function = base + spec['rva']
    owner = reader.u64(function + 0x10)
    require(owner == base + ACTOR_CLASS_RVA, 'function owner is not the expected Actor class')
    require(reader.u64(function + 0x20) == base + FUNCTION_CLASS_RVA, 'object is not the expected UFunction class')
    encoded_index = reader.u32(function + 0x18)
    if 'encoded_name' in spec: require(encoded_index == spec['encoded_name'], 'function encoded name changed')
    index = ((encoded_index - 0x02427223) * 0x6CAA3117) & 0xFFFFFFFF
    block = reader.u64(base + NAME_TABLE_RVA + (index >> 16) * 8)
    require(block != 0, 'function name block is unavailable')
    entry = block + (index & 0xFFFF) * 2
    length = ((struct.unpack('<H', reader.read(entry, 2))[0] >> 1) & 1023) ^ 0x2AD
    require(length == len(NAME_KEY_15), 'function name length changed')
    encoded_name = reader.read(entry + 2, length)
    decoded_name = bytes((((encoded_name[position] - NAME_KEY_15[position]) * 21) & 255) for position in range(length))[::-1]
    require(decoded_name == spec['name'], 'function name changed')
    parameter_size = (reader.u32(function + 0xC0) * 0x721B + 0xEC92) & 0xFFFF
    require(parameter_size == spec['size'], 'function parameter size changed')
    property_pointer = reader.u64(function + 0x98)
    for property_rva, element_size, parameter_offset, property_class_rva in spec['properties']:
        require(property_pointer == base + property_rva, 'function property chain changed')
        require(reader.u64(property_pointer + 0x18) == base + property_class_rva, 'function property type changed')
        require(reader.u32(property_pointer + 0x2C) == element_size and reader.u32(property_pointer + 0x3C) == parameter_offset, 'function property layout changed')
        property_pointer = reader.u64(property_pointer + 0x20)
    require(property_pointer == 0, 'function property chain has extra fields')
    thunk = reader.u64(function + 0xE0)
    require(thunk == base + spec['thunk_rva'], 'function native thunk changed')
    return function, thunk, owner, parameter_size


def controller_metadata(reader, controller, expected_actor, expected_wrapper):
    controller_class = reader.u64(controller + 0x20)
    require(controller_class != 0, 'controller class is unavailable')
    current = controller_class
    seen = set()
    while current and current not in seen and len(seen) < 32:
        if current == expected_actor: break
        seen.add(current)
        current = reader.u64(current + 0x40)
    require(current == expected_actor, 'controller class does not inherit Actor')
    vtable = reader.u64(controller)
    require(vtable != 0, 'controller vtable is unavailable')
    wrapper = reader.u64(vtable + 0x70)
    require(wrapper == expected_wrapper, 'controller ProcessEvent wrapper changed')
    scale = struct.unpack('<ddd', reader.read(reader.u64(controller + 0x1B0) + 0x220, 24))
    require(all(math.isfinite(value) and 0 < abs(value) < 1000000 for value in scale), 'controller root scale is invalid')
    return controller_class, wrapper, scale


def load_maps(pid):
    mappings = []
    with open(f'/proc/{pid}/maps', encoding='ascii') as source:
        for line in source:
            interval, rights, *_ = line.split()
            low, high = (int(value, 16) for value in interval.split('-'))
            mappings.append((low, high, rights))
    return mappings


def mapping_at(mappings, address):
    for low, high, rights in mappings:
        if low <= address < high: return low, high, rights
    raise RuntimeError(f'address {address:#x} is not mapped')


def require_rx(mappings, address, size, label):
    low, high, rights = mapping_at(mappings, address)
    require(address + size <= high and 'r' in rights and 'x' in rights and 'w' not in rights, f'{label} is not in one read-only executable mapping')


def find_pe_stack(mappings):
    candidates = []
    for index, (low, high, rights) in enumerate(mappings):
        if not (0x10000 <= low < 0x100000 and high <= 0x200000 and high - low >= 0x80000 and rights.startswith('rw') and 'x' not in rights): continue
        before = mappings[index - 1] if index else None
        after = mappings[index + 1] if index + 1 < len(mappings) else None
        if before and after and before[1] == low and before[2].startswith('---') and after[0] == high and after[2].startswith('r--'): candidates.append((low, high))
    require(len(candidates) == 1, f'expected one guarded low PE stack mapping, found {len(candidates)}')
    return candidates[0]


def check_process(pid):
    with open(f'/proc/{pid}/comm', encoding='ascii') as source:
        require(source.read().strip() == 'GameThread', 'target process is not GameThread')
    with open(f'/proc/{pid}/status', encoding='ascii') as source:
        for line in source:
            if line.startswith('Tgid:'):
                require(int(line.split()[1]) == pid, 'target ID is not the process leader')
                break
        else:
            raise RuntimeError('target process group is unavailable')
    with open(f'/proc/{pid}/stat', encoding='ascii') as source:
        fields = source.read().rsplit(')', 1)[1].split()
    require(len(fields) > 19, 'target start time is unavailable')
    return int(fields[19])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('--base', type=lambda value: int(value, 0), default=0x140000000)
    parser.add_argument('--local-index', type=int, default=0)
    parser.add_argument('--function', choices=FUNCTIONS, default='dot')
    parser.add_argument('--wait-ms', type=int, default=120)
    args = parser.parse_args()
    if args.pid <= 0 or args.base <= 0 or args.local_index < 0 or not 50 <= args.wait_ms <= 1000: parser.error('invalid PID, base, local index, or wait time')
    start_time = check_process(args.pid)
    with Reader(args.pid) as reader:
        first = resolve_context(reader, args.base, args.local_index)
        clock_before, frame_before = timer_sample(reader, first['timer_manager'])
        time.sleep(args.wait_ms / 1000)
        context = resolve_context(reader, args.base, args.local_index)
        require(context == first, 'world or local controller changed during preflight')
        clock_after, frame_after = timer_sample(reader, context['timer_manager'])
        require(clock_after > clock_before and frame_after > frame_before, 'TimerManager did not advance')
        function, thunk, owner, parameter_size = getter_metadata(reader, args.base, args.function)
        controller_class, wrapper, scale = controller_metadata(reader, context['controller'], owner, args.base + WRAPPER_RVA)
        tick = args.base + TICK_RVA
        safe_end = args.base + SAFE_END_RVA
        spin = args.base + SPIN_RVA
        require(reader.read(tick, 4) == bytes.fromhex('41574156'), 'FTimerManager::Tick entry bytes changed')
        require(reader.read(spin, 2) == bytes.fromhex('ebfe'), 'return spin bytes changed')
        require(reader.read(wrapper, 4) == bytes.fromhex('5657f682'), 'ProcessEvent wrapper bytes changed')
        mappings = load_maps(args.pid)
        for label, address, size in [('Tick', tick, 4), ('Tick safe range', safe_end - 1, 1), ('return spin', spin, 2), ('ProcessEvent wrapper', wrapper, 4), ('selected native thunk', thunk, 1)]: require_rx(mappings, address, size, label)
        stack_low, stack_high = find_pe_stack(mappings)
        require(resolve_context(reader, args.base, args.local_index) == context, 'world or local controller changed after mapping checks')
        require(reader.u64(context['controller'] + 0x1B0) == context['root'], 'controller root changed after mapping checks')
        require(reader.u64(reader.u64(context['controller']) + 0x70) == wrapper, 'controller wrapper changed after mapping checks')
    require(check_process(args.pid) == start_time, 'target process changed during preflight')
    dry_args = ['dry', args.pid, hex(tick), hex(safe_end), hex(stack_low), hex(stack_high), 32, hex(context['timer_manager'])]
    initial_parameters = bytes(parameter_size) if args.function == 'scale' else struct.pack('<Qf', context['controller'], 0.0)
    call_fields = [args.pid, hex(wrapper), hex(context['controller']), hex(function), hex(tick), hex(safe_end), hex(context['timer_manager']), hex(spin), hex(stack_low), hex(stack_high)]
    result = {'pid': args.pid, 'start_time_ticks': start_time, 'base': hex(args.base), 'world': hex(context['world']), 'game_instance': hex(context['game_instance']), 'timer_manager': hex(context['timer_manager']), 'timer_frame': frame_after, 'local_player': hex(context['local_player']), 'controller': hex(context['controller']), 'controller_class': hex(controller_class), 'controller_root': hex(context['root']), 'controller_scale': scale, 'function_kind': args.function, 'function': hex(function), 'function_owner': hex(owner), 'function_thunk': hex(thunk), 'parameter_size': parameter_size, 'initial_parameters_hex': initial_parameters.hex(), 'return_offset': 0 if args.function == 'scale' else 8, 'process_event': hex(wrapper), 'tick': hex(tick), 'safe_end': hex(safe_end), 'spin': hex(spin), 'pe_stack_low': hex(stack_low), 'pe_stack_high': hex(stack_high), 'dry_args': dry_args, 'call_fields': call_fields}
    if args.function == 'scale': result['getter_args'] = ['getter', *call_fields]
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, ValueError, struct.error) as error:
        print(f'controller getter preflight: {error}', file=sys.stderr)
        raise SystemExit(1)
