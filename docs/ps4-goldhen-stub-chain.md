# GoldHEN Update stub chain candidate

This is an offline design note, not an installed hook. The addresses below were read from `SceShellUI` PID 42 on 2026-11-29 and must be rediscovered after a ShellUI or GoldHEN restart. The saved read-only samples are `/tmp/ws-goldhen-update-callback-256.bin`, `/tmp/ws-goldhen-detour-object.bin`, and `/tmp/ws-goldhen-update-trampoline-64.bin`.

The existing `Sce.PlayStation.PUI.Application.Update` entry at `0x81a92e180` jumps to GoldHEN's callback at `0x9a000f160`. That callback is in a `prot=7` map and begins:

```asm
0x9a000f160: endbr64
0x9a000f164: push rcx
0x9a000f165: mov rax, [rip+0x67ad4]  ; [0x9a0076c40] = 0x88aa60aa0
0x9a000f16c: call qword ptr [rax+8] ; calls 0x20f390000
```

The object at `0x88aa60aa0` is in a writable heap map (`prot=3`). Its `+8` field is the original Update stub pointer `0x20f390000`, `+0x10` is stub size `0x1e`, `+0x18` is the Update entry, and `+0x20` is GoldHEN's callback. Its bytes at `+0x28` begin an absolute jump to that callback. The object layout after `+0x20` differs from the checked-in GoldHEN SDK layout, so the other fields need independent validation.

Changing the object's `+8` stub pointer is unsafe. GoldHEN's `Detour_RestoreFunction` copies the first `StubSize - 14 = 16` bytes from that pointer back to the Update entry, and `Detour_Destroy` unmaps the stub pointer. If `+8` pointed at Winshipping code during teardown, GoldHEN could copy the wrong instructions into PUI or unmap Winshipping code.

The stub at `0x20f390000` occupies a `prot=7` map. Its first 16 bytes are the displaced Update prologue:

```text
55 48 8b ec 48 83 ec 60 4c 89 6d e8 4c 89 75 f0
```

At `stub+0x10` it has `ff 25 00 00 00 00`, followed by an eight-byte absolute destination at `stub+0x16` (`0x20f390016`). That destination is currently `0x81a92e190`, the Update entry plus 16. The eight-byte literal lies within one cache line and one page. An exact-value atomic compare-and-swap of this literal could redirect execution to a Winshipping shim while leaving the Detour object's stub pointer and PUI text unchanged. GoldHEN's restore copies only the first 16 stub bytes, so this literal would not be copied into PUI; destroying the Detour would unmap the stub normally.

The shim would execute **after Update's prologue but before its body**, then tail-jump to `0x81a92e190`. It would need to preserve the incoming argument and transient register state, flags, SIMD state used by the managed ABI, and the existing stack frame. Calling the Update body as an ordinary function would be incorrect because its epilogue returns through the already established frame. The current Winshipping callback, which runs after the full original Update call, cannot be reused without a new ABI proof. Widget creation and frame updates at this earlier point also need a live UI-thread and visual check. These risks are why this candidate is not implemented yet.

Any future implementation must validate the live PUI jump, GoldHEN callback instruction bytes and computed global address, object identity, stub contents and size, map protections, destination literal, cache-line/page containment, and method identity before a compare-and-swap. It must never overwrite the object's stub pointer. After a successful swap, the Winshipping PRX must remain loaded even after restoration because a concurrent callback may have fetched its destination before the restore.
