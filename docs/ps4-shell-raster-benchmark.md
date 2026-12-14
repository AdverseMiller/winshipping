# ShellUI menu raster benchmark

On 2026-11-30, `bash tools/run_ps4_shell_menu_raster_bench.sh` rendered the default visible 1920×1080 menu 100 times after 10 warmup frames on the Ryzen 7 7800X3D host with Gentoo GCC 14.3.1 and `-O2`. The run measures `shell_menu_render_rgba` only, including its full-canvas clear and UI rasterization. It does not measure ShellUI texture upload, console CPU timing, or in-game scene capture.

| Raster path | Minimum | Median | P95 | Final RGBA FNV-1a |
| --- | ---: | ---: | ---: | --- |
| Per-pixel callback before span optimization | 4.271 ms | 4.447 ms | 6.395 ms | `f44d294e34709bd5` |
| Retained 64-byte row pattern with span callback | 0.695 ms | 0.763 ms | 0.824 ms | `f44d294e34709bd5` |

The new path avoids a function-pointer call and bounds check for every pixel in filled rectangles and the large rounded menu panel. Legacy callers still use the original pixel callback. `bash tests/run_ps4_shell_shared_menu_test.sh` passed byte-for-byte comparison against the legacy raster through menu navigation, and `bash tests/run_ui_span_raster_test.sh` passed a deterministic 200-frame comparison across clipped fills, rounded rectangles, borders, lines, text, bitmap, and llama drawing. Live PS4 timing must be remeasured after deploying a build with this change.
