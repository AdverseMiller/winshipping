# One-shot external call probe

This experimental Linux kernel module calls an existing Win64 function on a specified thread without modifying executable pages. The Linux monitor's vehicle flight now uses it through the reflected-call bridge. Build it for the running kernel before enabling flight.

This is a research tool. It is not integrated into the production monitor, and its addresses must be revalidated for every game build and process lifetime. The host client and module share [CallProtocol.h](../../src/platform/linux/call/CallProtocol.h), whose version and structure size are checked on each call.

## How it works

The controller registers task-bound hardware execution breakpoints at a caller-specified entry point and an existing RX `EB FE` return address. Both events are disabled initially; the return event is enabled first. A live request supplies the current GameInstance TimerManager address; the entry callback ignores Tick calls whose Win64 `RCX` points elsewhere. The entry handler disables its own event and queues `TWA_RESUME` task work. On the target thread, the work rechecks RIP and `RCX`, validates the writable stack mapping and optional identity guards, snapshots the affected stack bytes, saves `pt_regs` and FPU xstate, places a Win64 call frame and parameters on the stack, and redirects registers to the existing function. The native dummy may pass zero for the manager and identity guards.

When identity guards are supplied, task work reads the current world and controller slots, object vtable and class, the vtable's `ProcessEvent` entry, and UFunction outer, class, name token, encoded parameter span, and native thunk. It checks the decoded span against the requested buffer size and requires the native thunk page to be readable, executable, and nonwritable at dispatch. A mismatch returns `ESTALE` before any target stack write. Partial guard sets are rejected. The `getter` and `bench-getter` CLI modes still supply only the manager filter; the host reflected-call client supplies the full identity guard set.

The target-thread identity and stack mapping checks use nonblocking VMA read locks. A contended lock aborts the call before stack modification instead of waiting on another thread's mapping change.

When the function returns, the return breakpoint fires before the spin instruction executes. Its handler disables that event and queues restore work. The target thread copies output parameters, restores the saved stack bytes and xstate, and resumes its original instruction. The controller unregisters both perf events in process context. No callback or timer runs while the probe is idle.

The module accepts only RX, nonwritable entry and return mappings, requires the return bytes to be `EB FE`, validates the target stack VMA at dispatch, and limits parameters to 1024 bytes. It keeps an extra module reference while a call is active. If a callee never returns, the controller reports a timeout and leaves the call active for later status checks; it cannot safely unwind an arbitrary callee. An exited target is reaped by `status`.

An entry timeout requests cancellation before taking the work lock. If the call frame has already been injected, the return breakpoint and restore timer stay armed so the target can still return. If injection has not begun, cancellation removes the breakpoints after synchronizing with the target-thread work.

Task-bound perf breakpoints occupy two debug-register slots during a call and are visible to a native root observer. The implementation does not intercept or deny competing perf requests.

## Commands

```sh
./module.sh build
./module.sh load
./probe-cli dry TID SAFE_START SAFE_END STACK_LOW STACK_HIGH [MAX_CHECKS] [MANAGER]
./probe-cli call TID ENTRY SAFE_START SAFE_END SPIN STACK_LOW STACK_HIGH [TIMEOUT_MS]
./probe-cli getter TID ENTRY OBJECT FUNCTION SAFE_START SAFE_END MANAGER SPIN STACK_LOW STACK_HIGH
./probe-cli bench-getter COUNT TID ENTRY OBJECT FUNCTION SAFE_START SAFE_END MANAGER SPIN STACK_LOW STACK_HIGH
./probe-cli status
./probe-cli retry
./module.sh unload
./module.sh run COMMAND [ARG ...]
```

The [validated host CLI](../linux-reflected-call.cpp) has both address-based `preflight`/`call` modes and name-based `preflight-name`/`call-name` modes. The address-based form accepts explicit UFunction, owner, native thunk, property layout, semantic names, raw parameter hex, and expected `ProcessEvent` entry. The name-based form takes `PID BASE OBJECT OWNER_NAME FUNCTION_NAME PARAM_HEX [WORLD] [OBJECT_SLOT]`; it walks the target's current class and function lists to derive those addresses and up to four verified property fields before the same preflight. `PARAM_HEX` contains the complete raw parameter buffer in memory order, including space for output fields. The local controller is recognized directly, and its root component's live owner slot is inferred. Other targets need an explicit readable, nonexecutable pointer slot containing `OBJECT`. Pass `0` for `WORLD` when supplying a slot without a pinned world address. A protected `---s` native thunk or vtable makes discovery or preflight fail closed.

The CLI also has `status` and `retry` modes. `status` reports a retained stalled call; `retry` only schedules another bounded restoration attempt after confirming that the driver is stalled. Neither mode forces a register unwind. The host call path refreshes cached mappings once on preflight failure and does not retry a reflected call after an ioctl failure.

`module.sh` validates the module vermagic and resolves the two unexported task-work symbols from `/proc/kallsyms` using `/bin/csu`. It performs no game call. The CLI opens a root-only device, so invoke it with `/bin/csu` when needed. `call` targets the included native dummy; `getter` accepts explicit object and UFunction addresses and sends a zeroed 24-byte output block.

`module.sh run` loads the probe only when needed, executes the supplied command, and unloads it afterward if this invocation loaded it. A failed command still triggers unload; a retained stalled call prevents unload and remains available to `status` and `retry`.

`dry` defaults to no manager filter for the native dummy. For a live read-only safe-point check, pass both `MAX_CHECKS` and the dynamically validated current TimerManager address as `MANAGER`. The dummy build disables compiler-inserted CET entry bytes so its printed `spin` address points directly to the required `EB FE` bytes.

`bench-getter` accepts 1–30 repetitions and is pinned to the single portal `GetActorScale3D` identity listed below. It checks every returned vector against `(1, 1, 1)` and stops on the first error; it does not retry a stalled call. It reports p50, p95, and maximum entry handler, return handler, and injection-to-restore times. [StrictPreflight.py](StrictPreflight.py) derives the current manager from the world and GameInstance, checks its owner back-pointer and mappings, and can compare it with the requested `MANAGER`. [FrameSampler.py](FrameSampler.py) samples the TimerManager clock and frame count around the benchmark and passes `MANAGER` to that preflight immediately before the first call.

Any replacement script passed to `FrameSampler.py --preflight` must accept the requested manager address as its first argument. The getter thunk's protected page can temporarily map as `---s`; the strict preflight stops until that page is executable again.

[ControllerGetterPreflight.py](ControllerGetterPreflight.py) resolves the first local controller from the current world instead of using the Creative portal. Run it as root with a current GameThread PID and select `--function dot` or `--function scale`. It validates the GameInstance timer, controller Actor ancestry and root scale, selected UFunction name and property layout, executable mappings and bytes, and guarded PE stack. Its JSON output supplies manager-filtered `dry_args`, call addresses, parameter bytes, and the return offset. It performs only read operations. The dot form uses the controller itself as its Actor pointer argument and has a float output at byte 8; the scale form has a 24-byte vector output. A protected or changed native thunk makes the preflight fail closed.

## Native dummy result

The native dummy completed 51 calls, including 50 consecutive calls with correct output and no SIGTRAP. The 50-call median from register redirect to register restore was 0.89 µs (p95 1.39 µs). Median entry and return overflow handler times were 260 ns and 191 ns. This is native dummy evidence; it does not establish game-call safety or frame-time impact.

After adding the manager filter, five more native dummy calls with `MANAGER=0` returned the expected output and completed at stage `DONE` with status zero. Their injection-to-restore times were 1.69, 0.86, 0.88, 0.82, and 0.77 µs. The module was unloaded afterward.

After adding the identity guards, another five native dummy calls with all optional guards zero completed with status zero and expected output. Their injection-to-restore times were 1.32, 0.93, 0.91, 0.86, and 0.88 µs. Later live client calls exercised the full guard set; see the [investigation record](../../docs/linux-external-function-access.md).

After the target-thread mapping checks were made nonblocking and the shared ABI was established, a native dry run and five more dummy calls completed with expected output. Their injection-to-restoration times ranged from 0.86 to 1.51 µs. The module was unloaded afterward.

After entry-timeout cancellation was synchronized with frame injection, 100 native calls using a 1 ms timeout produced 93 completions and seven bounded timeout responses. The driver returned idle after every request. A separate `module.sh run` test queried idle status and confirmed that the wrapper unloaded the module.

The validated host client later called `SceneComponent.K2_GetComponentScale` on the controller's root component in a stable lobby through the base `ProcessEvent` entry. Its 24-byte output was `(1,1,1)`, stage 5/status zero, with a 6.442 µs full pause. A post-call read found the root scale unchanged and the game and monitor alive; the module was unloaded. A prior attempt as a match ended returned `-EAGAIN` before injection and the driver returned idle. The [investigation record](../../docs/linux-external-function-access.md) distinguishes these results and the Actor calls.

## Single live getter result

After a read-only preflight of the active GameThread, portal actor, `GetActorScale3D` UFunction, executable mappings, and parameter size, one call through the actor's virtual `ProcessEvent` wrapper returned `(1.0, 1.0, 1.0)`, matching the portal root's separately read scale. The call parked the GameThread for 2.54 µs, with 822 ns entry and 391 ns return overflow handlers. The post-call status was idle; the GameThread and existing monitor remained alive, and the same preflight passed again. The module was unloaded afterward. This establishes one getter call on that build and target; it does not validate setters, other functions, or a frame-time distribution.

The observed 2026-12-13 target used GameThread TID `4155962`, Tick entry `0x1445a0dd0`, GameInstance TimerManager `0x7ff3be3f2dc0`, portal actor `0x7ffa7e293c00`, its `ProcessEvent` wrapper `0x149658902`, `GetActorScale3D` UFunction `0x1573cf7c0`, and existing RX return bytes `EB FE` at `0x140107e2e`. The PE stack VMA was `0x12000-0x110000`; the getter's decoded parameter size was 24 bytes. These are evidence from one process, not durable offsets.

## Bounded getter benchmark

Thirty calls on the same target returned `(1, 1, 1)` and completed with status zero. Times are in nanoseconds:

This benchmark preceded the `RCX` manager filter. Later filtered calls succeeded in Creative, the lobby, and a regular match, but these benchmark numbers describe the earlier path.

| Measure | p50 | p95 | Maximum |
| --- | ---: | ---: | ---: |
| Entry overflow handler | 601 | 741 | 992 |
| Return overflow handler | 251 | 330 | 331 |
| Injection to register restore | 1,633 | 2,174 | 2,384 |

The injection-to-restore interval starts after the entry callback has prepared the stack and FPU snapshot. It excludes target preflight, breakpoint registration, and that preparation work.

`FrameSampler.py` read TimerManager `+0x80` clock and `+0x98` frame counter about once per millisecond before, during, and after the calls. Intervals that crossed a phase boundary were excluded:

| Phase | Frame intervals | Game clock p50 | p95 | Maximum |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 60 | 33.384 ms | 33.389 ms | 33.398 ms |
| During calls | 13 | 33.386 ms | 33.395 ms | 33.395 ms |
| After calls | 59 | 33.385 ms | 33.394 ms | 33.398 ms |

The first observed poll after each frame change gives a separate wall-clock estimate. This count assigns one additional boundary interval to the call phase:

| Phase | Observed wall intervals | p50 | p95 | Maximum |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 60 | 33.004 ms | 34.006 ms | 34.010 ms |
| During calls | 14 | 33.001 ms | 34.017 ms | 34.017 ms |
| After calls | 59 | 33.002 ms | 34.013 ms | 36.003 ms |

There were no missed frames in this sample. The live target was running at about 30 FPS in the background; the call phase lasted 0.483 seconds. Polling resolution, its observer cost, and the small number of during-call frames limit what this comparison can show. It does not establish foreground or long-run frame-time behavior. Raw read-only samples were saved to `/tmp/winshipping-bp-frame-bench.csv` on the test host. The post-benchmark status was idle, the portal scale was unchanged, and the module was unloaded.
