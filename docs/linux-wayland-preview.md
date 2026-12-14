# Wayland overlay preview

`make linux-wayland-preview` builds `build/wayland-overlay-preview`. Run it in a
KDE Plasma Wayland session with `WAYLAND_DISPLAY` set. Press Ctrl+C in its
terminal to close it.

The preview uses the Wayland layer-shell protocol and shared-memory ARGB
buffers. It fills the compositor-selected output with a transparent,
click-through surface and draws a small banner using the project's shared UI
rasterizer. It does not attach to a process, inspect other windows, capture
keyboard input, or generate pointer input. The Linux game runtime still uses
its existing X11 backend.

Build dependencies: `wayland-client` development files, `wayland-scanner`, a
C++17 compiler, and `pkg-config`. The vendored layer-shell and xdg-shell XML
files in `third_party/wayland` retain their upstream copyright notices. The
layer-shell XML comes from [KDE layer-shell-qt](https://github.com/KDE/layer-shell-qt/blob/master/src/wlr-layer-shell-unstable-v1.xml).

The preview currently uses the compositor's chosen output and surface-local
coordinates. It does not track a particular window or compensate for a game's
viewport or display scale.
