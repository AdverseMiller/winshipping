# Linux reflected-call API benchmark

The baseline source is Git commit `97578df` on `linux-call-sync-bench-20261213`. Both runs used the same GameThread (`4155962`), current game image (`0x140000000`), `Actor.GetVelocity` on the local controller, a 24-byte output buffer, and the same one-shot breakpoint driver. The game was running in the background near 30 FPS. Each run made 30 sequential calls in one process; all returned a zero vector and completed with driver stage 5/status zero.

| Measure | Worker API, p50 | Direct `Execute`, p50 | Worker API, p95 | Direct `Execute`, p95 |
| --- | ---: | ---: | ---: | ---: |
| Call to result | 33.606 ms | 33.383 ms | 33.665 ms | 33.424 ms |
| Driver ioctl | 16.972 ms | 33.289 ms | 17.635 ms | 33.344 ms |
| Host time outside ioctl | 16.445 ms | 0.089 ms | 17.669 ms | 0.105 ms |
| GameThread pause | 4.358 µs | 4.528 µs | 5.340 µs | 5.280 µs |

The host time is `call_wall_ns - ioctl_wall_ns` for each call. Statistics exclude the first call, which creates the attachment and warms the reflected-function cache. The direct API reduced median host overhead by about 16.36 ms, or 99.5%. Total latency changed little because the driver waits for the next `FTimerManager::Tick`; time spent in the old worker before the ioctl overlapped that wait. The game-thread pause measures injection through restoration and does not include host preflight or waiting for Tick.

The [worker log](before.log) and [direct log](after.log) contain the raw timings. [worker-benchmark.cpp](worker-benchmark.cpp) is the baseline probe with its original call body repeated 30 times; it was compiled against the baseline `CallBridge`, `CallWorker`, and `CallExecution` sources from commit `97578df`. The direct run used `build/linux-call-benchmark 4155962 0x140000000 0 0 30`. The driver module was unloaded after each run, and the game and existing monitor remained alive.

This is a short background-game comparison. It does not measure foreground frame times, long-run CPU load, or calls to functions with side effects. The bridge is currently unused by product features; calling synchronous `Execute` from a render or refresh loop would make that loop wait for the next Tick.

## Ioctl breakdown

After the API was changed to four required positional arguments, another 30 repeated calls used the same getter and target. The raw [timing log](ioctl-breakdown.log) records the host and driver timestamps. The figures below exclude the first call and are medians:

| Interval | Median |
| --- | ---: |
| Whole ioctl | 33.300 ms |
| Armed breakpoint to Tick entry | 33.289 ms |
| Tick entry to register redirect | 2.325 µs |
| Register redirect to restoration | 1.784 µs |
| Estimated ioctl setup and cleanup outside the armed interval | 9.037 µs |

The setup and cleanup figure is the measured ioctl wall time minus the driver's armed-to-completed interval, so it is an estimate across two clocks. The next-Tick wait accounts for nearly all ioctl latency in this background 30 FPS run. Reusing or removing a few microseconds of driver setup would barely change total latency; a more frequent verified game-thread safe point would be needed for a material reduction.
