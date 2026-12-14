# PS4 local syscall reader benchmark

`Ps4debugProcessMemory` uses ps4debug-NG syscall 258 to read a target PID. Its batch path sorts requested game addresses, combines nearby reads, stages the result, and publishes caller buffers only after every read succeeds. The current implementation reuses bounded scratch buffers between batches and a separate scratch buffer for larger single reads. It merges gaps of at most 512 bytes only within one 16 KiB PS4 page, matching [ps4debug-NG's page size](https://github.com/Pharaoh2k/ps4debug-NG/blob/master/kdebugger/include/proc.h); contiguous or overlapping reads may span pages. A failed combined read falls back to the original requests.

## Repeatable host benchmark

Build and run the self-contained fake-transport benchmark from the repository root:

```sh
g++ -Isrc -O3 -std=c++17 -Wall -Wextra -Wpedantic -Werror tools/bench_ps4_ps4debug_reader.cpp src/platform/ps4/memory/Ps4debugProcessMemory.cpp -pthread -o /tmp/bench-ps4-ps4debug-reader
taskset -c 7 /tmp/bench-ps4-ps4debug-reader
```

Use any CPU permitted by the host's affinity mask in place of `7`. Each result is the median of five 3,000-frame runs. The fake reader copies from a local 2 MiB buffer and counts calls and bytes; it does **not** execute a PS4 syscall. `packed-48` models nearby fields, `spaced-256` models fields spread across one page, and `sparse-4096` models unrelated objects. The individual mode issues one read per field and cannot provide batch-wide output atomicity.

Measured on an AMD Ryzen 7 7800X3D host, pinned to CPU 7, with GCC `-O3`:

| Scenario | Previous batch CPU time | Current batch CPU time | Previous calls | Current calls | Current requested bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| 128 fields, stride 48 B | 1.93 µs/frame | 1.43 µs/frame | 1 | 1 | 6,104 B/frame |
| 64 fields, stride 256 B | 2.07 µs/frame | 0.82 µs/frame | 64 | 1 | 16,136 B/frame |
| 128 fields, stride 4 KiB | 4.25 µs/frame | 1.60 µs/frame | 128 | 128 | 1,024 B/frame |

These measurements isolate the user's batch-planning and copy overhead. The 256-byte case trades 15,624 extra copied bytes for 63 fewer kernel read calls; the actual PS4 tradeoff remains unmeasured. The previous column was measured from the pre-optimization working tree with the same benchmark source and compiler flags.

After adding reusable staging for single reads, the same host benchmark measured 1.47, 0.84, and 1.59 µs/frame for the three batch scenarios. The fake transport's individual reads are faster in CPU time because they do not pay a real syscall cost; the call counts are the useful comparison until a live game sample is available.

## Live ShellUI observations

On 2026-11-29, the first reader-enabled PRX loaded in ShellUI PID 42 while the current target `eboot.bin` PID 66 was running. Its game-read counters stayed at PID 0 because the local VM-map structure was incorrectly laid out as 64 bytes with the name last. The installed ps4debug-NG ABI uses a packed 58-byte record with the 32-byte name first, followed by three 64-bit values and a 16-bit protection field. The corrected build attached to PID 66 and completed captures with no failed reads. A host test now asserts the record size and critical field offsets.

In the running the current target lobby, the corrected build reported 26 read calls and 477 requested bytes for a recent capture, with 122–304 µs recent capture times and a 2,738 µs observed peak. During a five-second low-overhead counter sample it completed 37 captures, or about 7 Hz, while the independent pad sampler also ran at about 7 Hz. ShellUI's graphics heap was already rejecting texture allocations and had logged swap pressure; these rates describe that degraded session, not the reader's attainable cadence. No populated-match frame distribution has yet been measured.

The same session exposed a display bottleneck during controller navigation. The 1920×1080 frame is 8,294,400 bytes. Live frame build times were commonly about 40–58 ms, with a 94 ms observed peak. Successful retained-texture uploads were commonly about 11–14 ms, but failed attempts took around 292–296 ms. The failed attempts returned `-8`; KLog recorded `ScePsmResourceHeap` rejecting a fresh 8,294,400-byte allocation, after which the old code removed and recreated the panel. A later four-tile build reduced each request to 2,073,600 bytes and retained the last good panel on an upload failure, but the same graphics heap eventually rejected those smaller allocations too. The tiled menu then appeared frozen, so its callback was restored and its panel removed. These values came from `tools/ps4_shell_game_monitor.py` while a person exercised the menu and the monitor performed read-only ps4debug queries; they are not a controlled steady-state frame-rate benchmark. A reusable texture update path is needed before claiming sustained 60 Hz display.

## Console performance to record

The reader exposes optional per-frame counters. Call `beginReadStatistics()` before a scene sample and `endReadStatistics()` after all its synchronous reads. The result reports syscall attempts, requested bytes, and failed syscall attempts, including fallback reads. It does not claim how many bytes a failed syscall transferred. With measurement disabled, the counters are not updated.

The ShellUI scanner times a full scene sample around the read batches and exports these counters as `g_shellGameReadStats`; `tools/ps4_shell_game_monitor.py` reads them and the ShellUI frame counters from the exact versioned PRX. Once the game process attaches, record at least 300 frames in a populated the current target match after warmup and report median, 95th percentile, maximum, and frames over the 16.67 ms budget. Separate scanner time from ShellUI image generation and display time. Host results above cannot establish the console's kernel-copy latency or final overlay frame rate.

The reader's correctness gate is `make test-ps4-ps4debug-memory`. It covers coalescing, page-boundary avoidance, failed-read fallback, unchanged outputs on failure, invalid requests, and size bounds. The optimized source also cross-compiles against OpenOrbis v0.5.4.
