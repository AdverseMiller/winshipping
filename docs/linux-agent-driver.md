# Linux game agent: driver boundary

The Linux program currently reads through the direct `/dev/winshipping_mem` driver. The in-game agent must execute Unreal calls on a valid game thread. The PS4 agent does that with a validated `ProcessEvent` hook, while its controller owns scanning and feature logic. The Linux build has the command wire and a local preload experiment, but no verified Linux game-thread hook or execution payload. For the strict external-only investigation, see [Linux external function access](linux-external-function-access.md).

## Inspected eBPF behavior

`~/programs/eac-ebpf/Kernel/ProcessProtection.bpf.c` denies `ptrace_access_check` and `ptrace_traceme` against protected game tasks. Its `mmap_file` and `file_mprotect` handlers emit executable-file events and return zero. Its `file_open` handler can reject writes to tagged files. Thus the published eBPF source does not itself reject every user-mode library mapping. EAC's user-mode service can use those events and other checks; this source alone does not establish that preload would survive game startup. Preload remains a local transport experiment, not the title loader.

The existing `winshipping_ptrace` driver only raises `CAP_SYS_PTRACE` for a root caller. That cannot override a later `lsm/ptrace_access_check` result of `-EPERM`, so it is not a loader for a protected title.

`linux-memory-mapper` obtains the target `mm_struct` and maps selected target VMAs into the *caller* of `/dev/map`. It does not add VMAs to the target process, schedule work on a target thread, or provide a user-mode call gate. The current private file aliases are read-only. Its interface therefore cannot load the agent or call Unreal functions in the title.

## Historical in-game loader proposal

This proposal would place code inside the title and does not meet the strict external-only constraint.

A real loader needs a separate, versioned driver command interface and target identity bound to a process lifetime. Before any game write, it needs a verified PE image and build, a target-owned executable region or supported mapping method, the Windows x64 calling convention, and a game-thread dispatch site with validated code bytes and lifetime. The driver should establish and remove only the agent entry and its memory; feature planning and commands remain in the external program. The in-game payload would use the existing command wire and reject reflected calls until its hook is active. Unload must restore every patched slot before releasing code memory.

The PS4 43.11 `ProcessEvent` RVA and vtable index belong to a different PE build than the Linux 43.11 profile. The Linux profile has no validated `ProcessEvent` RVA or index. Reusing the PS4 values risks patching unrelated code. There is no driver load command in this repository yet. The first live proof is read-only image and hook-site identification for the current Linux title, followed by an isolated load/unload test without reflected calls.
