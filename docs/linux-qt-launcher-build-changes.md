# Linux build changes from the Qt launcher fork

For the Melee Unlocked maintainer. It explains what changes in the Linux build and release when the Qt launcher
(GHCANX/melee-unlocked, branch `main`) is merged, and what to do about each change. Each section ends with a checklist
that a person or a coding agent can follow as written.

Windows code is not changed: nothing the Windows launcher or game compiles was edited. The changes below are to the
Linux build, the Linux release package, and one shared patch file.

## Summary

| # | Change | Who it affects | Action needed |
|---|---|---|---|
| 1 | The Linux launcher is built with Qt 6 by default | Anyone building Linux, including the WSL step of a Windows release | Install the Qt packages once |
| 2 | The release package bundles Qt | The Linux tarball (about 68 MB more unpacked) | None |
| 3 | `meleevs-native.patch` applies again on a fresh checkout | Every Source Port build from a fresh checkout, Windows and Linux | Merge the one-line fix |
| 4 | The Linux Gecko function list was regenerated on Debian | Linux and macOS builds | Regenerate it on your release machine |
| 5 | The old ImGui launcher is kept as a fallback | Linux builds | None; remove it later |

## 1. Qt is now needed to build the Linux launcher

**What changed.** `tools/build_linux.py` has a new option, `--launcher-ui imgui|qt`, and its default is `qt`. It is
passed to CMake as `MELEE_LAUNCHER_UI`. The Qt launcher's code is in `port/linux/launcher/qt/` and its UI-free logic
in `port/linux/launcher/core/`.

**What happens without Qt.** `build_linux.py` stops before configuring, with this message:
`the launcher needs Qt 6.4 or newer with Widgets and Svg: sudo apt install qt6-base-dev qt6-svg-dev qt6-wayland
qt6-base-dev-tools (or build the older launcher without Qt: --launcher-ui imgui)`.

**Why this matters for Windows releases.** `tools/build_linux_release.sh` says that `publish_release.ps1` runs it
before every publish, under WSL. That script is not in the repository, so the fork could not change it. The
`build_linux_release.sh` file itself is unchanged: it calls `build_linux.py` with no `--launcher-ui`, so it builds
Qt. If the WSL machine has no Qt packages, the Linux part of the release stops with the message above.

**Qt version.** The code uses only the Qt 6.4 API, which is what Ubuntu 24.04 ships (6.4.2). It was also built and
tested with Qt 6.8.2 on Debian 13.

Checklist:
- [ ] On the release machine (WSL Ubuntu 24.04), run once:
      `sudo apt install qt6-base-dev qt6-svg-dev qt6-wayland qt6-base-dev-tools`
- [ ] Check it: `pkg-config --modversion Qt6Core Qt6Widgets Qt6Svg` prints 6.4 or newer for each.
- [ ] To release with the old launcher instead, pass `--launcher-ui imgui` to both `build_linux.py` lines in
      `tools/build_linux_release.sh`.

The full Linux package list is in `docs/linux-native-0.9.md` under "Build".

## 2. The release package bundles Qt

**What changed.** `tools/package_linux_release.py` copies Qt into the tarball, so players need no Qt installed:
- the Qt libraries go to `lib/` with the other bundled libraries;
- the Qt plugins (X11, Wayland, image formats, icons) go to `lib/qt/plugins/`;
- a `qt.conf` beside `MeleeUnlocked` points Qt at those plugins;
- the xcb-util helpers that Qt's X11 plugin needs (`libxcb-icccm`, `libxcb-image`, `libxcb-keysyms`,
  `libxcb-render-util`, `libxcb-cursor`, `libxcb-util`) are bundled;
- `licenses/qt-LGPL-3.0.txt`, a line in `NOTICE`, and Qt notes in the player README.

Qt adds about 68 MB unpacked. The packaged folder was tested on clean Ubuntu 24.04 and Fedora containers with no Qt
installed, under X11 and Wayland.

Qt's `offscreen` platform plugin is not bundled, so `QT_QPA_PLATFORM=offscreen` does not work with a packaged build;
use a real or nested X/Wayland display to test it.

Checklist: none. The packaging script handles it.

## 3. The game patches apply again on a fresh checkout

**The problem in upstream today.** The game sources come from the decomp submodule, and
`tools/prepare_native_sources.py` applies five patch files to it, in order. A patch only applies when the lines
around each edit match exactly.

On 12-08, `melee-native.patch` changed one line in `src/melee/if/ifnametag.c`, adding the replay name tag:

```
         || mu_code_tag(*slot) == 1 || mu_replay_tag(*slot)   /* a replay's recorded name (12-08) */
```

`meleevs-native.patch` adds its MeleeVS lines right below that line, but still expects the old version of it:

```
          || mu_code_tag(*slot) == 1
```

So on a fresh checkout, `prepare_native_sources.py` stops with
`error: patch failed: src/melee/if/ifnametag.c:285`. Checkouts prepared before 12-08 keep working, because the
script skips patches that are already applied.

**The fix.** In `sourceport/patches/meleevs-native.patch`, that one context line (a line starting with a space, which
the patch only looks for) now matches the new version. No added or removed line changed, so the prepared game sources
are exactly what the patches already intended. This affects Windows and Linux Source Port builds the same way.

Checklist:
- [ ] Apply the fix (fork commit `890fc3e2`), or make the same one-line edit.
- [ ] Check it on a fresh checkout:
      `git submodule update --init sourceport/extern/melee` then `python tools/prepare_native_sources.py`
      prints `Prepared the released native Melee sources.`

## 4. The Linux Gecko function list was regenerated on Debian

**What it is.** `sourceport/game/shim/mu_gecko_functions_linux.inc` lists the game functions that a Gecko code may
make "return at once" on the Source Port. It is generated by `tools/gecko_functions.py` from the built game library,
because the compiler decides which functions are inlined or too short to overwrite. `build_linux_release.sh` runs
`gecko_functions.py --check` and stops if a listed function is no longer safe.

**What changed.** The fork's release was built on Debian 13 with GCC 14.2.0, whose output differs from Ubuntu's
GCC 14. The check failed there, so the list was regenerated as the release script says to. The new list has 1,121
fewer functions. On builds using it, Gecko codes that rewrite one of those functions do nothing instead of risking a
crash.

`mu_gecko_functions.c` uses this file for every non-Windows build, so macOS builds use it too. Windows uses its own
`mu_gecko_functions.inc`, which is unchanged.

**What to do.** The list must match the compiler of the machine that builds the release. On the Ubuntu release
machine, the Debian list passes the check (it is a smaller set), but it drops functions that Ubuntu's build could
allow.

Checklist:
- [ ] After building both game libraries on the release machine, regenerate the list:
      `python3 tools/gecko_functions.py --linux --objdump objdump build-linux-game/melee_game.dbg build-linux-game-compat/melee_game.dbg`
- [ ] Rebuild both game libraries (it is compiled in), then run the release script's check again.
- [ ] Or keep upstream's own version of the file when merging, if the release machine already passes the check
      with it.

## 5. The ImGui launcher is kept as a fallback

The old Dear ImGui launcher was rebuilt on the same core and is in `port/linux/launcher/imgui/`; the old
`launcher_linux.cpp` and `launcher_linux_lobby.inl` are deleted. `--launcher-ui imgui` builds it without Qt.
The game's own settings window still uses ImGui, so `full_imgui` stays either way.

The cutover plan in `linux-launcher-qt/10-testing-and-cutover.md` suggests one release with Qt as the default and
ImGui still in the tree, then removing `port/linux/launcher/imgui/`, the zenity and kdialog helpers and the
`MELEE_LAUNCHER_UI` option.

Checklist: none until that release has shipped with no blocking Linux launcher reports.

## Things that did not change

- The Windows launcher, game and their tests (`port/tests/launcher_*`).
- `launcher.ini`: the Qt launcher reads and writes the Windows key names and keeps lines it does not know.
- `MeleeUnlocked --play` and `--update` still work without a window.
- The Lab view packs still come from the `content-1` release (`MeleeUnlocked-Lab.zip`), checked by hash as before.

## Tests to run after merging

On Linux, from the repository root:

```sh
python3 tools/build_linux.py --test
```

The launcher's own tests are the `linux_launcher_*` and `linux_updater` ctests (nine in all): the core, the skin
palette, the updater, the page screenshots (with and without the YouGame stand-in) and the room and watch
directories. A launcher-only build that does not need the recompiler output is described in
`linux-launcher-qt/dev/launcher-only/`.

More detail on each part of the launcher is in `linux-launcher-qt/README.md` and the phase files beside it.
