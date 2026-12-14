#!/usr/bin/env python3
"""Sample the game's timer clock around one bounded getter benchmark."""

import argparse
import ctypes
import csv
import fcntl
import math
import os
import struct
import subprocess
import sys
import threading
import time


BIND = 0x40045740
READ = 0x40185741
HEADER_SIZE = 0xA0
DEFAULT_PREFLIGHT = os.path.join(os.path.dirname(__file__), 'StrictPreflight.py')


class Span(ctypes.Structure):
    _fields_ = [('address', ctypes.c_uint64), ('offset', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class Batch(ctypes.Structure):
    _fields_ = [('spans', ctypes.c_uint64), ('data', ctypes.c_uint64), ('count', ctypes.c_uint32), ('size', ctypes.c_uint32)]


class TimerReader:
    def __init__(self, pid, manager):
        self.fd = os.open('/dev/winshipping_mem', os.O_RDONLY | os.O_CLOEXEC)
        fcntl.ioctl(self.fd, BIND, struct.pack('<i', pid))
        self.span = Span(manager, 0, HEADER_SIZE)
        self.data = (ctypes.c_ubyte * HEADER_SIZE)()
        self.batch = Batch(ctypes.addressof(self.span), ctypes.addressof(self.data), 1, HEADER_SIZE)
        self.request = bytearray(ctypes.string_at(ctypes.addressof(self.batch), ctypes.sizeof(self.batch)))

    def sample(self):
        fcntl.ioctl(self.fd, READ, self.request, True)
        raw = bytes(self.data)
        clock = struct.unpack_from('<d', raw, 0x80)[0]
        frame = struct.unpack_from('<Q', raw, 0x98)[0]
        if not math.isfinite(clock) or clock < 0 or frame == 0:
            raise ValueError(f'invalid TimerManager sample: clock={clock}, frame={frame}')
        return time.monotonic_ns(), frame, clock

    def close(self):
        os.close(self.fd)


def sample_loop(reader, samples, stop, failures, interval_ns):
    next_due = time.monotonic_ns()
    previous = None
    while not stop.is_set():
        try:
            current = reader.sample()
            if previous and (current[1] < previous[1] or current[2] < previous[2] - 1e-6):
                raise ValueError(f'TimerManager regressed: previous={previous}, current={current}')
            samples.append(current)
            previous = current
        except Exception as error:
            failures.append(str(error))
            stop.set()
            return
        next_due += interval_ns
        remaining = (next_due - time.monotonic_ns()) / 1e9
        if remaining <= 0:
            next_due = time.monotonic_ns() + interval_ns
        else:
            stop.wait(remaining)


def percentile(values, percentage):
    if not values:
        return float('nan')
    ordered = sorted(values)
    index = math.ceil(len(ordered) * percentage / 100) - 1
    return ordered[max(0, index)]


def summarize(samples, boundaries):
    begin, baseline_end, during_begin, during_end, after_end = boundaries
    phases = {
        'baseline': (begin, baseline_end),
        'during': (during_begin, during_end),
        'after': (during_end, after_end),
    }
    for label, (low, high) in phases.items():
        phase_samples = [item for item in samples if low <= item[0] < high]
        clock_intervals = []
        wall_intervals = []
        sample_gaps = [(right[0] - left[0]) / 1e6 for left, right in zip(phase_samples, phase_samples[1:])]
        missed_frames = 0
        boundary_intervals = 0
        last_change = samples[0] if samples else None
        for item in samples[1:]:
            if item[1] == last_change[1]:
                continue
            frame_delta = item[1] - last_change[1]
            if frame_delta > 1 and low <= item[0] < high:
                missed_frames += frame_delta - 1
            if low <= last_change[0] < high and low <= item[0] < high and frame_delta == 1:
                clock_delta = (item[2] - last_change[2]) * 1000
                if clock_delta > 0:
                    clock_intervals.append(clock_delta)
                    wall_intervals.append((item[0] - last_change[0]) / 1e6)
            elif (low <= last_change[0] < high) != (low <= item[0] < high):
                boundary_intervals += 1
            last_change = item
        if not phase_samples:
            print(f'{label}: no samples')
            continue
        frame_delta = phase_samples[-1][1] - phase_samples[0][1]
        clock_delta = phase_samples[-1][2] - phase_samples[0][2]
        duration = (high - low) / 1e9
        print(f'{label}: duration_s={duration:.3f} samples={len(phase_samples)} sample_gap_p95_ms={percentile(sample_gaps, 95):.3f} frames={frame_delta} clock_delta_s={clock_delta:.6f} missed_frames={missed_frames} boundary_intervals={boundary_intervals}')
        print(f'{label}: game_clock_frame_ms p50={percentile(clock_intervals, 50):.3f} p95={percentile(clock_intervals, 95):.3f} max={max(clock_intervals, default=float("nan")):.3f} n={len(clock_intervals)}')
        print(f'{label}: observed_wall_frame_ms p50={percentile(wall_intervals, 50):.3f} p95={percentile(wall_intervals, 95):.3f} max={max(wall_intervals, default=float("nan")):.3f} n={len(wall_intervals)}')


def write_csv(path, samples, boundaries):
    begin, baseline_end, during_begin, during_end, after_end = boundaries
    with open(path, 'w', newline='', encoding='utf-8') as destination:
        writer = csv.writer(destination)
        writer.writerow(['monotonic_ns', 'phase', 'frame', 'game_clock_s'])
        for timestamp, frame, clock in samples:
            phase = 'baseline' if begin <= timestamp < baseline_end else 'during' if during_begin <= timestamp < during_end else 'after' if during_end <= timestamp < after_end else 'preflight'
            writer.writerow([timestamp, phase, frame, f'{clock:.9f}'])


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('manager', type=lambda value: int(value, 0))
    parser.add_argument('--baseline-seconds', type=float, default=2.0)
    parser.add_argument('--after-seconds', type=float, default=2.0)
    parser.add_argument('--interval-ms', type=float, default=1.0)
    parser.add_argument('--preflight', default=DEFAULT_PREFLIGHT)
    parser.add_argument('--csv')
    parser.add_argument('command', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.command and args.command[0] == '--':
        args.command.pop(0)
    if not args.command or args.baseline_seconds <= 0 or args.after_seconds <= 0 or not 0.5 <= args.interval_ms <= 20:
        parser.error('supply a benchmark command and positive durations; interval must be 0.5-20 ms')
    return args


def main():
    args = parse_args()
    with open(f'/proc/{args.pid}/comm', encoding='ascii') as source:
        if source.read().strip() != 'GameThread':
            raise RuntimeError('target is no longer GameThread')
    reader = TimerReader(args.pid, args.manager)
    first_sample = reader.sample()
    print(f'manager={args.manager:#x} initial_frame={first_sample[1]} initial_clock_s={first_sample[2]:.6f}')
    samples = []
    failures = []
    stop = threading.Event()
    sampler = threading.Thread(target=sample_loop, args=(reader, samples, stop, failures, int(args.interval_ms * 1e6)), daemon=True)
    command_result = None
    begin = time.monotonic_ns()
    try:
        sampler.start()
        stop.wait(args.baseline_seconds)
        baseline_end = time.monotonic_ns()
        if failures:
            raise RuntimeError(failures[0])
        if len(samples) < 2 or samples[-1][1] <= samples[0][1] or samples[-1][2] <= samples[0][2]:
            raise RuntimeError('TimerManager frame counter or clock did not advance during baseline')
        preflight = subprocess.run([sys.executable, args.preflight, hex(args.manager)], capture_output=True, text=True)
        print(f'preflight_exit={preflight.returncode}')
        if preflight.stdout:
            print(preflight.stdout.rstrip())
        if preflight.stderr:
            print(preflight.stderr.rstrip(), file=sys.stderr)
        if preflight.returncode:
            raise RuntimeError('strict preflight failed; benchmark was not run')
        during_begin = time.monotonic_ns()
        command_result = subprocess.run(args.command, capture_output=True, text=True)
        during_end = time.monotonic_ns()
        if command_result.stdout:
            print(command_result.stdout.rstrip())
        if command_result.stderr:
            print(command_result.stderr.rstrip(), file=sys.stderr)
        print(f'benchmark_exit={command_result.returncode}')
        stop.wait(args.after_seconds)
        after_end = time.monotonic_ns()
    finally:
        stop.set()
        if sampler.is_alive():
            sampler.join()
        reader.close()
    if failures:
        raise RuntimeError(failures[0])
    boundaries = begin, baseline_end, during_begin, during_end, after_end
    summarize(samples, boundaries)
    if args.csv:
        write_csv(args.csv, samples, boundaries)
        print(f'raw_samples={args.csv}')
    print('Frame intervals are inferred from 1 ms read-only polling; timestamp quantization and the polling observer affect the estimates.')
    return 0 if command_result and command_result.returncode == 0 else 1


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, ValueError) as error:
        print(f'frame sampler: {error}', file=sys.stderr)
        raise SystemExit(1)
