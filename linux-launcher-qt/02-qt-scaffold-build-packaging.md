# 02. Qt scaffold, build and packaging

Read `README.md` and `00-architecture.md` first. Needs phase 01 merged.

## Goal

A Qt 6 Widgets build of `MeleeUnlocked` that opens an empty main window, keeps the window-free command lines,
and ships in the release tarball with every Qt file it needs. The tarball must run on a desktop that has no Qt
installed.

## Files

- New: `port/linux/launcher/qt/main.cpp`, `MainWindow.{h,cpp}`, `resources.qrc`, `qt/CMakeLists.txt`
- Edit: `port/linux/launcher/CMakeLists.txt` (the `MELEE_LAUNCHER_UI` option), `tools/build_linux.py`
  (pass the option, and check for Qt with a clear install hint), `tools/package_linux_release.py` (Qt plugins,
  `qt.conf`, licenses), `docs/linux-native-0.9.md` (add `qt6-base-dev qt6-svg-dev` to the apt line)
- CI: `.github/workflows/source-checks.yml`, if it builds the Linux launcher, gets the same packages.

## Steps

1. CMake: `set(MELEE_LAUNCHER_UI "imgui" CACHE STRING "qt or imgui")`. For `qt`, use
   `find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Svg)`, `qt_standard_project_setup()`, then
   `qt_add_executable(melee_launcher ...)` with `OUTPUT_NAME MeleeUnlocked`, linking `melee_launcher_core` and
   `Qt6::Widgets Qt6::Svg`. Keep the existing rpath options (`$ORIGIN/lib`, `--enable-new-dtags`). The Qt
   sources must not get the compat force-include.
2. `main.cpp`: call `core::run_cli(argc, argv)` before creating `QApplication`, so `--play` and `--update` never
   need a display. Then set `QGuiApplication::setHighDpiScaleFactorRoundingPolicy(PassThrough)`, create the
   application with name and organisation "Melee Unlocked", call `core::init`, show `MainWindow`, and run the
   event loop. Call `core::shutdown()` on `aboutToQuit`. Keep the beta-switch restart (`execv("/proc/self/exe")`)
   after the loop.
3. `MainWindow`: a fixed rail placeholder and a `QStackedWidget` with one placeholder page per rail item. Add the
   status label and the core tick `QTimer` described in architecture rule 3.
4. Packaging. Qt plugins are loaded at run time, so `ldd` does not see them. In `package_linux_release.py`:
   - Find the plugin folder with `qtpaths6 --query QT_INSTALL_PLUGINS`. Copy `platforms/libqxcb.so`,
     `platforms/libqwayland-generic.so`, `platforms/libqwayland-egl.so` (when present), `wayland-shell-integration/`,
     `wayland-graphics-integration-client/`, `xcbglintegrations/`, `imageformats/` (png, jpeg, gif, svg, ico)
     and `iconengines/` into `lib/qt/plugins/`.
   - Run the existing `ldd`/`bundled()` walk on every copied plugin too, so their dependencies land in `lib/`.
   - Write `qt.conf` next to `MeleeUnlocked` with `[Paths]` `Prefix=.` `Plugins=lib/qt/plugins`.
   - `libxcb*`, `libxkbcommon`, `libwayland*`, `libfontconfig` and `libfreetype` stay system libraries (already in
     `SYSTEM_LIBRARIES`). Add `libxcb-cursor` to the README's needs if Qt asks for it at run time.
   - Copy Qt's `LICENSES/LGPL-3.0-only.txt` (or the distro's `/usr/share/doc/libqt6core6t64/copyright`) into the
     licenses folder as `qt-LGPL-3.0.txt`, and add a line to `NOTICE` naming the Qt version.
5. Add `QT_QPA_PLATFORM` handling for Steam Game Mode (gamescope). Try `wayland;xcb` and fall back to `xcb` if
   Wayland fails. Document the variable in the player README.

## Acceptance

- [x] `python3 tools/build_linux.py` with `-DMELEE_LAUNCHER_UI=qt` builds `MeleeUnlocked` on Ubuntu 24.04 with
      gcc-14 and Qt 6.4.2. (2026-12-10: built in an Ubuntu 24.04 container with gcc-14 and Qt 6.4.2, with no errors
      and no new warnings, and all six tests pass there. It was built through a launcher-only wrapper project,
      because the full `build_linux.py` run needs `MELEE_PORT_GEN` and the game build. `build_linux.py --launcher-ui
      qt` passes the option.)
- [x] The packaged tarball, unpacked on a clean Ubuntu 24.04 and a clean Fedora (or Arch) container with no Qt
      packages, opens the window under X11 and Wayland. Check with `QT_DEBUG_PLUGINS=1` that every plugin loads
      from `lib/qt/plugins`. (2026-12-10: the Qt 6.4.2 folder made by the packaging script's Qt steps was run in
      clean `ubuntu:24.04` and `fedora:latest` containers. They had only the desktop's own libraries (Mesa,
      X11/xcb, Wayland, fontconfig, sound) and no Qt or xcb-util files. The window opened under Wayland and X11 in
      both, and every plugin loaded from `lib/qt/plugins`. With `patchelf`, every Qt library also loads from
      `lib/`. This check showed that Qt's X11 plugin needs the xcb-util helpers, which clean systems lack, so
      `package_linux_release.py` now bundles them (`BUNDLED_XCB_UTIL`). The full tarball was not built, because it
      needs the game build.)
- [x] `MeleeUnlocked --play ...` and `--update` work with no `DISPLAY` or `WAYLAND_DISPLAY` set. Both existing
      Python tests pass against the Qt build. (2026-12-10: all six `linux_launcher|linux_updater` ctests pass.)
- [x] The tarball size increase is recorded in the PR (expect about 30–50 MB unpacked). (2026-12-10: Ubuntu 24.04,
      Qt 6.4.2: about 68 MB unpacked for the Qt libraries, their dependencies and the plugins. About 30 MB of that
      is ICU's data file. Debian's Qt 6.8.2 is about 70 MB.)
- [x] `-DMELEE_LAUNCHER_UI=imgui` still builds the old launcher. (2026-12-10: builds and passes the same tests.)
