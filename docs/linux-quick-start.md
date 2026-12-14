# Linux quick start

The Linux executable uses two kernel modules: `winshipping_mem` for process reads and `winshipping_call_bp` for vehicle flight's reflected calls. Build both modules against the **running** kernel. Install its matching kernel headers/build tree, Clang/LLVM, a C++17 compiler, `pkg-config`, and development headers for X11, Xrender, Xfixes, Xcomposite, XTest, and Xext.

From a fresh clone, on an X11 session:

```sh
make -j4 linux
make linux-memory-driver
tools/linux-call-bp-probe/module.sh build

# Use /bin/csu on a host that provides it; otherwise use your root command.
sudo /usr/bin/env insmod "$PWD/src/platform/linux/memory/driver/winshipping_mem.ko"
tools/linux-call-bp-probe/module.sh load

sudo /usr/bin/env DISPLAY="$DISPLAY" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME/.config}" "$PWD/build/winshipping-linux" --debug
```

On the original Gentoo host, replace each `sudo` with `/bin/csu`; `module.sh` selects `/bin/csu` or `sudo` itself. The call-driver loader checks the module version against `uname -r` and resolves its required task-work symbols. Start the game first or leave the monitor running while it starts. The Linux offset profile is for Fortnite 44.00 CL-61384392; a different game build requires updated, verified offsets. Vehicle flight starts disabled on each monitor launch and requires the call module. The optional `stage-linux-agent` preload is a separate diagnostic and is not needed for vehicle flight.

After stopping the monitor, unload the modules when finished:

```sh
tools/linux-call-bp-probe/module.sh unload
sudo /usr/bin/env rmmod winshipping_mem
```
