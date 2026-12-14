# ShellUI module-handle query

`ShellModuleQuery.elf` is a small diagnostic loaded into one pinned `SceShellUI` process. Its own code only reads process identity, the module list, module metadata, and `shell_probe_identity` exports. It accepts exactly one export inside the pinned PRX executable map and requires the module's shared code base and size to fit that map. It writes the positive module handle and observed code metadata to a 64-byte result struct. It issues no GoldHEN unload command.

Build for the observed ShellUI process and exact PRX map. This example pins the active `wsui` module; replace the range and output directory for an inert module:

```sh
PS4_PAYLOAD_SDK=/path/to/ps4-payload-sdk/libPS4 WINSHIPPING_EXPECTED_SHELL_PID=42 WINSHIPPING_EXPECTED_MODULE_RX_START=0x804718000 WINSHIPPING_EXPECTED_MODULE_RX_END=0x804720000 PS4_SHELL_QUERY_OUTPUT_DIR=/tmp/winshipping-shell-module-query-active ./src/platform/ps4/display/shell/load/query/build.sh
```

The ELF exports `g_shellModuleQueryResult`. The active-map example build has ELF entry value `0`, result value `0x3d0`, and SHA-256 `26deb338314029d8896712089dba47faabcf7219b2a8cec7ef7b159caa681c0c`; rebuilds must derive the offset and hash again. The result has magic `0x57535148444c3031`, the pinned RX range, the identity symbol address, status, module handle, match count, module-list count, code base and size, and module-info syscall status. Status `2` means one validated handle; negative statuses mean a guard or lookup failed. A previous query returned `-3` because its OpenOrbis first-segment protection check did not match the loaded module; this revision checks only the code base and size fields shared with the payload SDK and reports their raw values on failure.

The host query tool verifies the current PID, title, exact module map name, and RX range before sending the ELF, then uses ps4debug `CMD_PROC_ELF_RPC` (`0xBDAA0010`) to load it. The installed ps4debug-NG kernel handler **starts a thread at the ELF entry** and returns that entry address. An entry of `0x4000` is valid here because ps4debug allocates the first free virtual map. The tool checks that entry and result occupy one readable, writable, executable map, reads the result at `entry + (g_shellModuleQueryResult - ELF e_entry)` through ps4debug `PROCESS_READ`, waits at most five seconds, and rechecks process identity and mapping. It never calls command 7 or writes the returned handle into the console. Example:

```sh
python3 tools/ps4_shellui_module_query.py --host 192.168.1.26 --pid 42 --module wsui-5ec08e7df34f321d.prx --rx-start 0x804718000 --rx-end 0x804720000 --elf /tmp/winshipping-shell-module-query-active/ShellModuleQuery.elf --sha256 26deb338314029d8896712089dba47faabcf7219b2a8cec7ef7b159caa681c0c
```

This is an **active injection diagnostic**, despite the query code's read-only behavior. ps4debug loads the ELF into ShellUI, starts a thread, and its kernel handler may change the protection of a map named `executable` to `VM_PROT_ALL`; it does not restore that protection. The current `executable` map was already protection `7` before this query, but that must be rechecked for every target. The loaded query ELF remains mapped until the ShellUI process ends. Do not run this solely to obtain a handle if that process-side effect is unacceptable.
