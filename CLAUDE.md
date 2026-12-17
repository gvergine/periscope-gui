# periscope-gui

Qt 6 Widgets desktop app (C++17, CMake) for Periscope. It connects to `periscoped` from the `periscope-qnx` repo over PWP (spec: `docs/pwp.md` in periscope-qnx).

## Layout

- `src/PwpClient.*`: TCP connection, `FrameParser`, commands
- `src/EventStore.*`: columnar event storage, string interning, remapping of daemon string ids per stream (reset on every HELLO)
- `src/EventModel.*`: table model; rows are an index into the store, filters rebuild the index
- `src/Capture.*`: `.pscap` files (magic + raw HELLO/STRINGS/EVENTS frames)
- `src/MainWindow.*`: UI
- `third_party/periscope-qnx`: git submodule pinned to a periscope-qnx release tag; the GUI uses only its `include/pwp/pwp.h`. Never edit it here: change the protocol upstream, release it there, then move the submodule to the new tag (`git -C third_party/periscope-qnx checkout vX.Y.Z` and commit)

## Build and test

`cmake -S . -B build && cmake --build build && ctest --test-dir build` (Qt 6.4+). Tests run with `QT_QPA_PLATFORM=offscreen`.

To try against a real daemon on Linux: build periscope-qnx with `cmake --preset host`, run `periscoped -a 127.0.0.1`, then `periscope --connect 127.0.0.1 --watch <name>` and run a program with `LD_PRELOAD=.../libperiscope.so`. `--screenshot file.png --screenshot-delay ms` grabs the window and quits, useful for checking the UI headless.

Against real QNX: in periscope-qnx, `tools/vm/vm.sh start` boots a QNX 8 QEMU VM whose PWP port is forwarded to `127.0.0.1:7770`; start `periscoped` there (`vm.sh ssh`, with `nohup` so it outlives the session) and connect the GUI to `127.0.0.1`.

## Rules

- Keep the store columnar; never add per-event objects.
- Colours follow `assets/brand/README.md`: amber `#F59E0B` for failures.
- CI (`.github/workflows/build.yml`) packages `.deb` (Ubuntu's Qt), NSIS `.exe` and `.dmg` (Qt 6.10 from install-qt-action; Qt 6.8 fails on current macOS SDKs, which dropped the AGL framework). `qt_generate_deploy_app_script` needs Qt 6.5+, which is why Linux packaging uses distro Qt and depends on it.
- Licence headers: Apache-2.0, SPDX line at the top of each source file.
