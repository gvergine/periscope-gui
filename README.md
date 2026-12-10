<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/brand/svg/lockup-on-dark.svg">
    <img src="assets/brand/svg/lockup.svg" alt="Periscope" height="72">
  </picture>
</p>

# periscope-gui

**See which files your QNX processes open, live, and which opens fail.**

The desktop app for [Periscope](https://github.com/gvergine/periscope-qnx). It connects to `periscoped` on a QNX 8 target, lets you choose which processes to watch, and shows every `open`, `openat`, `creat`, `fopen`, `freopen` and `opendir` they make. Failed opens are tinted amber; `EACCES` and `EPERM`, the usual signs of a secpol denial, stand out more.

![Periscope connected to a QNX 8 target: filtering failed opens, inspecting an EACCES on /dev/usb/io-usb-otg, then watching a non-root process denied an SSH host key](docs/demo.gif)

## Features

- **Connect** to a target by host and port (default 7770).
- **Watch by name**, including processes that have not started yet, or double-click a running process. Optionally record failures only.
- **Event table** that stays fast with millions of rows: events are stored column by column with interned strings, and filters build an index instead of copying.
- **Filters**: process name or PID, path substring or regular expression, call type, failures only.
- **Detail pane**: every field of the selected event, decoded flags, and how often the same path was opened and failed.
- **Drop counters** in the status bar when a process's ring buffer overflowed, so lost events are never silent.
- **Captures**: save a session as `.pscap` and reopen it later; export the shown events as strace-style text.

## Install

Packages for Linux (`.deb`, amd64 and arm64), Windows (`.exe` installer, x64) and macOS (`.dmg`, Apple Silicon) are built by GitHub Actions on every push; tagged versions attach them to a [release](https://github.com/gvergine/periscope-gui/releases). The packages are not signed yet, so Windows SmartScreen and macOS Gatekeeper warn on first start.

## Build

Requirements: Qt 6.4 or later (Widgets, Network; Test for the tests), CMake 3.21 or later, a C++17 compiler.

```sh
git clone --recurse-submodules https://github.com/gvergine/periscope-gui
cd periscope-gui
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

On Ubuntu 24.04, `sudo apt install qt6-base-dev` is enough. Packages: `cd build && cpack`.

## Use

```sh
periscope                                        # then type the target in the toolbar
periscope --connect 10.0.2.15 --watch myservice  # connect and watch on startup
periscope session.pscap                          # open a saved capture
```

To try it without QNX, build [periscope-qnx](https://github.com/gvergine/periscope-qnx) for Linux (`cmake --preset host`), start `periscoped`, and run any program with `LD_PRELOAD=build/host/libperiscope.so`.

## Protocol

The GUI speaks PWP, the Periscope Wire Protocol, defined in periscope-qnx (`docs/pwp.md`). Its header comes from `third_party/periscope-qnx`, a git submodule pinned to a periscope-qnx release (v0.1.0 for this version). In an existing clone without it, run `git submodule update --init`.

## Licence

Apache-2.0. See [LICENSE](LICENSE).
