# Linux target performance trace, 2026-12-10

## Live setup

- the current target Windows client through GE-Proton11-14, D3D12 through vkd3d-proton, on Xorg `:1`.
- Ryzen 7 7800X3D, Linux 7.3.5-zen1, NVIDIA RTX 2080 SUPER with driver 595.99.02.
- the current target capped at 240 FPS. Primary display 1920x1080 at 360 Hz; secondary display 1920x1080 at 50 Hz.
- Winshipping overlay at 1920x1080. Its setting changed from 360 Hz to 120 Hz during tracing.

## Measurements

The game used about 3.2 to 3.5 CPU cores. In one 12-second cycle sample, about 71% of self cycles were in mapped game code, 5.1% in `libnvidia-glcore`, 6.5% in the kernel overall, and 0.9% in the NVIDIA kernel module. The game had roughly 83,000 context switches and 14,000 CPU migrations per second during an earlier 10-second sample. CPU pressure was under 1%, the performance governor was active, and NTSYNC was built into the running kernel.

The GPU was typically 70% to 90% busy, held P0 at 2025 MHz, stayed near 60 C, and showed no thermal or power throttling. PCIe ran at generation 3 x16. VRAM use was about 1.7 GiB of 8 GiB. No NVIDIA Xid errors appeared in the kernel log. Memory and IO pressure were near zero.

The original overlay uploaded one full 1920x1080 ARGB image through `XPutImage` on every update. Each image is 8,294,400 bytes. At the observed 120 Hz setting, this accounts for about 995 MB/s before other graphics traffic. Xorg spent about 65% of its sampled CPU cycles inside `nvidia_drv.so`. A 7-second original-overlay sample recorded 2.758 CPU seconds across Xorg, the overlay, and xcompmgr, or 0.394 core. Seven NVIDIA samples averaged 1,103,725 KB/s of PCIe receive traffic. The game window produced 235.9 XDamage updates per second, close to the 240 FPS cap. XDamage updates are a cadence proxy, not a direct presentation counter.

## Change and live result

The X11 overlay now compares 128x64 pixel tiles with the preceding frame and uploads only changed horizontal tile runs. It falls back to a full image when more than half the pixels are in changed tiles or more than 256 runs would be needed. It invalidates its prior frame on hide or resize. The overlay refresh setting and raster output were not changed.

The focused dirty-image test reconstructs the exact final image across static, moving, clearing, full-screen, and odd-sized frames. Its 100-frame sparse box case transferred 25.7% of full-frame pixels. The main `build/winshipping-linux` target built successfully and is running with the new code.

With the 120 Hz setting and the optimized main build, a 7-second sample recorded 1.067 CPU seconds across Xorg, the overlay, and xcompmgr, or 0.152 core. A separate sample measured Xorg alone at 0.075 core versus 0.294 core with the original overlay. Seven NVIDIA samples averaged 716,538 KB/s PCIe receive traffic, a 35.1% reduction. GPU use remained near 70%. The game window produced 237.3 XDamage updates per second with a 4.22 ms median and 5.95 ms p99 interval. These samples were taken during live play, so scene variation limits claims about actual FPS gains.

The 15% Linux versus Windows under KVM FPS gap is not yet quantified in a matched uncapped scene. The current 240 FPS cap masks headroom. The measured kernel and NVIDIA module CPU shares do not support a kernel or module patch. The `VKD3D_CONFIG=no_descriptor_heap` setting remains in place because it is a current GE-Proton NVIDIA workaround.
