# ShellUI synthetic frame sender

This is a one-shot PS4 PayLoader diagnostic for the ShellUI loopback receiver at `127.0.0.1:35679`. It runs from the current `ScePartyDaemon`, verifies its GoldHEN PID, name, and title, and verifies the pinned `SceShellUI` PID, name, and title before connecting. It resolves `sceNetSocket`, `sceNetConnect`, `sceNetSend`, and `sceNetSocketClose` only from the unique mapped `libSceNet.sprx`, and the log and sleep functions only from the unique `libkernel_sys.sprx`. Each resolved pointer must fall inside that module's code range.

It sends exactly eight validated v2 raster frames of 16×16 RGBA pixels. The marker moves right and down every 500 ms; each frame is at most 1,072 bytes, and each nonblocking send has at most 16 partial-send attempts. It closes its socket on failure or after the eighth frame. Receiver disconnect clears the marker; this diagnostic tests frame delivery and update timing, not a persistent menu.

Build with current read-only process IDs, after the ShellUI receiver reports it is active:

```sh
PS4_PAYLOAD_SDK=/path/to/ps4-payload-sdk/libPS4 WINSHIPPING_EXPECTED_SOURCE_PID=45 WINSHIPPING_EXPECTED_SHELL_PID=42 ./src/platform/ps4/display/shell/send/build.sh
```

`make test-ps4-shell-sender-frame` checks every frame's wire header, position, pixel bytes, sequence, and rejection of duplicate sequences. The build rejects unresolved imports, dynamic dependencies, non-relative relocations, SIMD memory operations, and more than 16 KiB BSS per load segment. The sender has been built and tested offline only. It must not be used to infer visual output or ShellUI frame rate until the live receiver, display, and UI work timing have been measured.
