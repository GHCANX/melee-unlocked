# Changelog: the Linux Qt launcher fork

For the Melee Unlocked maintainer and the coding agent reviewing this work. It covers every change on
**GHCANX/melee-unlocked `main`** compared to **Hero88go/melee-unlocked `main` at `bae44468` (1.0.71)**.

The fork has all of upstream up to 1.0.71 and no upstream commit is missing. On top of that it has 180 files changed
(about 15,000 lines added, 2,900 removed). **No file that the Windows launcher or game compiles was changed.**

Section 4 covers the build and release changes, with checklists for what to do on the release machine.

## Commits

| Commit | What it does | Size |
|---|---|---|
| `bebd5841` | The new Qt launcher, the UI-free core, tests, packaging and the plan (merged by `193915af`) | 178 files |
| `10910614` | Merge of upstream 1.0.71; one conflict resolved in `tools/yougame_fake/fake_site.py` | 1 file resolved |
| `ec292992` | Two Windows 1.0.71 launcher fixes copied to the Linux core | 2 files |
| `233b29e7` | Follow account switches made in the Slippi Launcher, as Windows 1.0.71 does | 3 files |
| `890fc3e2` | `meleevs-native.patch` applies again; the Linux Gecko list regenerated on Debian | 2 files |

## How to review

Read in this order:
1. `linux-launcher-qt/README.md` and `00-architecture.md`: the plan, the rules it followed, and the layering.
2. `port/linux/launcher/core/launcher_core.h`: the whole public API between the logic and the window (about 500
   lines, no Win32, Qt, SDL or ImGui header).
3. The "As built" section of each phase file in `linux-launcher-qt/` (04 to 10): what was built, where it differs
   from Windows on purpose, what was tested and what was not.
4. The areas marked **Review closely** below.

The rules the work followed (from the plan's README): don't change Windows behaviour; keep `MeleeUnlocked --play`
and `--update` working without a window; keep `launcher.ini` compatible both ways, with the Windows key names, and
keep lines it doesn't know; use the Windows launcher's English so `lang/*.txt` applies.

---

## 1. What players get: the Linux launcher now matches Windows' Brawl Online look

Before this, the Linux launcher was a Dear ImGui window with its own layout. It is now a Qt 6 window drawn at the
Windows launcher's coordinates, with the same pages, words and behaviour as Windows' default look, Brawl Online.
Melee's font and button frame come from the player's own disc, as on Windows.

### The frame (phase 03)
- **Sidebar:** Play, Spectate, Game, Replays, Mods, Build, the Beta lobby button, Bailey (or the player's own
  picture), the player's card, and the tools row (settings, look, Send logs, Discord). Up and Down move between
  pages.
- **Online / Friends rail:** search, tabs, rank badges, the Elo switch, the player menu, Add a friend, empty states.
- **Status line:** Slippi, YouGame, mods, version, "Launch with YouGame extension", language and update. Each part
  is clickable and does what Windows' `status_click` does.
- **Colours and size:** the palette is built from `skincolor=`, and the window size is kept as `skinsize=`.

### Game and Build pages (phase 04)
- **Game page:** the disc field, GAME BUILD (Source Port or Vanilla), PLAY, and the version, Slippi, YouGame,
  extension and mods rows, the note, Choose version and Send recent game logs.
- **Popups, as Windows' menus:** Choose version, Slippi accounts, YouGame.
- **Prompts:** What's new on the first start of a version; the update prompt with "Install updates automatically
  from now on" (`autoupdate=1` then installs without asking while no game runs); the crash offer.
- **Discs:** drag and drop a disc image onto the window; Windows' refusal text for a disc that isn't 1.02.
- **Versions:** an older version installs into `Versions/<v>-legacy` and becomes active; `--play` uses the active
  version.
- **Linux differences:** GAME BUILD has no Static Recomp (Windows only). A missing `melee_source` says to extract the
  archive again, since Linux has no repair download. The Build page only holds the build pick (open question below).

### Replays (phase 05)
- **The card list:** stock icons, connect-code pills in port colours, the winner's crown, date, length, stage, file
  name. It is a painted scroll area with 84-pixel rows, so thousands of replays scroll without a model.
- **Toolbar, as Windows has it:** Search, Sort (saved), Hide short games, Browse..., Refresh, Save replays, Watch
  live, Watch Replay, Clear queue, Watch queue (n), "Show it as it was played (uses the .trace file)".
- **Card actions:** Delete with a "Sure?" second click (to the Trash, with its `.trace`), the queue badge, Stats,
  Watch. Right-click: Show in folder, Keep replays compressed, Compress all, Uncompress this replay, Uncompress all.
- **Replay folder... menu:** Choose folder..., Open, Use the Replays folder next to the launcher.
- **Stats view:** the header with players, ports and crown, previous and next, Overall (best value in gold), Kills,
  Openings & Conversions, and the Network and timing graph for replays with a `.trace`, with hover details.
- **Linux differences:** "Delete (to the Trash)" instead of the Recycle Bin. New on Linux: the batch progress in the
  status line ("Compressing replays: 3 of 40") and "Stop compressing" while it runs.

### Mods (phase 06)
- **The Windows layout:** cards with the five button places, the On/Off box, the footer row (Open Mods folder, Use
  it where it is, Refresh).
- **Getting and building mods:** packs are built from the player's own disc. Linux checks the pinned patch's
  sha256 before and the official output hash after, using native `xdelta3` and `7z` (bundled in `tools/`, else the
  system's). A catalog row without an output hash is never installed on Linux.
- **Dropped files:** `.zip`, `.7z`, `.xdelta` and `.gci` go to Mods; on the Mods page a disc counts as a mod disc.
- **One catalog for both launchers:** the built-in catalog is extracted at build time from Windows'
  `launcher_mods.inl` by `port/linux/launcher/extract_mod_catalog.py`, so Windows stays unedited and the lists can't
  drift. The published `mods-catalog-2.json` replaces it when it answers, as on Windows.
- **Linux differences:** only the Source Port runs here, so the 20XX Hack Pack and Melee 3D (Static Recomp builds)
  and the plugins (SHFFL, Perfect Pivot: Windows DLLs) show "Not supported yet".
- **Tested with real files:** 20XX TE v2d r4 installs, toggles, plays and removes; Akaneia Builder 1.0.1 builds the
  official disc in 53 seconds.

### YouGame lobby (phase 07)
- **Play and Spectate:** the in-game count, the queues, the rank card with sparkline, public rooms, the room code
  box, live matches.
- **Sign-in with a YouGame code:** one sign-in shared with the game rows, as on Windows. Disconnect revokes and
  removes it.
- **The Beta lobby** (`lobbybeta=1`): the party card with Invite, Leave and Create room; public rooms beside public
  chat; the Create room dialog (privacy, size, password, mode, stocks, items); Invite to party and Join their party;
  direct messages as docked chat windows.
- **Your card:** your main and tier, and the mains grid (up to three; the first is your picture).
- **The game's in-game lobby view** (`set_lobby_view`) now gets the same `lobby_view_json` as Windows.

### Languages, looks and the desktop (phase 08)
- **Languages:** `lang/<code>.txt` through the shared `launcher_lang.h`, from `language=` or the desktop's language,
  matched by the English wording as on Windows. Changing language restarts the launcher, as on Windows. Checked at
  720x480 in German, Japanese, Russian and Simplified Chinese. Korean needs a Hangul font (`fonts-noto-cjk`).
- **Look menu and Launcher color:** Windows' colour wheel; the launcher recolours while dragging, Apply saves
  `skincolor=`, Esc restores.
- **`meleeunlocked://` links:** `play/<ranked|unranked|doubles|ranked-doubles|friends>` starts the game with
  `--open-mode` (and `--open-char` for ranked and unranked). With the game already open, the link is written to
  `User/open-request.json` instead of starting a second game.
- **One launcher per folder:** a second start hands its link to the open launcher and quits (a user-only local
  socket). Windows opens a second launcher instead.
- **Applications menu entry:** asked once; writes the `.desktop` file, icon and URL handler, and rewrites them if
  the folder moves.
- **Custom rail picture:** "Choose a picture..." and "Bring back Bailey", with Windows' words and file names.
- **Controller navigation:** the GameCube adapter (through libusb, the game's own adapter code) or the first SDL2
  controller moves Melee's hand over the window; A clicks, B is Escape, Start is Enter, the C-stick scrolls. It only
  reads while the launcher is active and no game runs, and lets go of the adapter so the game can claim it.
  Wayland doesn't let programs move the mouse pointer, so the hand is drawn inside the window.
- **The easter egg:** ported from `launcher_egg.cpp`, by keyboard or controller.

### Updates since the first merge
- **1.0.71 parity (`ec292992`):** the clearer Mods message for a disc that plays but isn't a clean 1.02 copy; room
  cards never show more faces than players; Your party reads 1/6 alone.
- **Slippi Launcher account follow (`233b29e7`):** switching accounts in the Slippi Launcher switches Melee
  Unlocked too; the account picked in Melee Unlocked stays in the Slippi menu.

---

## 2. Architecture: what moved where

### A UI-free core (phase 01)
All launcher logic moved out of the old `launcher_linux.cpp` and `launcher_linux_lobby.inl` (both deleted) into
`port/linux/launcher/core/`, built as the static library `melee_launcher_core`:
- `launcher_core.h` is the only header a front end includes. It is plain C++17 with no Win32, compat, SDL, ImGui or
  Qt header, and was checked to compile on its own.
- The core files (`launcher_core.cpp`, `mods_core.cpp`, `yglobby_core.cpp`, `lobby_core.cpp`, `links_core.cpp`,
  `pad_core.cpp`, `lang_core.cpp` and others) are compiled with the Linux compat layer force-included, so they can
  reuse Windows-shaped shared code.
- Long work (stats, trace loading, compress all, mod builds, network calls) runs on worker threads with cancel
  flags. The window calls `core::tick()` every frame.

Two front ends sit on top, picked by the CMake option `MELEE_LAUNCHER_UI`:
- `port/linux/launcher/qt/`: the new launcher (default).
- `port/linux/launcher/imgui/`: the old ImGui launcher, rebuilt on the same core and kept as a fallback build.

### The Windows lobby file compiles unchanged on Linux
Instead of splitting `port/app/launcher_yglobby.cpp` (3,469 lines of GDI painting and data), which would have needed
a Windows build to check, the Windows file is compiled as is into the core. `core/win_ui/` provides no-op stand-ins
for its window, GDI and GDI+ names, so only its data half runs. `core/yglobby_core.cpp` bridges it to plain UTF-8
structs. The party room (`launcher_room.cpp`) is compiled the same way. **Effect:** Linux gets Windows' lobby
behaviour exactly, and lobby fixes made on Windows reach Linux with no Linux edit (1.0.71's chat change did).

### New shared headers in `port/app/`
Plain C++ with no Win32, written so Windows can adopt them later. Windows still has its own inline copies; switching
it over needs a Windows build, so it was not done.
- `launcher_replay_stats.h`: the Replays rules (search words, hide short games, length sorts, m:ss clocks, the
  Overall rows, port and stage colours).
- `launcher_skin_palette.h`: the Brawl Online palette from `skincolor=`, checked against Windows' values by
  `port/tests/launcher_skin_palette_test.cpp`.
- `launcher_slippi_accounts.h`: the Slippi account list (keep, list, use, use the Slippi Launcher's, and the new
  follow).

### Small additions to the Linux compat layer
`port/linux/compat/` (also used by the Linux game) gained a few names the shared lobby code needs (`.bmp` header
structs, `WINHTTP_QUERY_RETRY_AFTER`, a WebSocket close frame) and two test-only switches, both active only with
`MELEE_LAUNCHER_TEST` set: web addresses are logged instead of opened in a browser, and a `127.0.0.1:PORT` YouGame
site is reached over plain HTTP so tests can use the local stand-in. **Review closely:** these are the only changes
in code the Linux game also compiles.

---

## 3. Bugs found and fixed along the way

- **A link could start a second game.** Testing with the real 1.0.67 release showed that a `meleeunlocked://` link
  started a second game when the first had been started by another launcher process or by `--play`.
  `core::game::running_anywhere` now looks for a running `melee_source` process, so the link goes to the open game.
- **The launcher hung on exit with the adapter reader running.** It now releases the adapter before
  `core::shutdown`.
- **Test runs contacted yougame.co.** The Play page loads the public counts even signed out, so earlier test runs
  asked the real site (read only). Test runs now default `MELEE_YOUGAME_SITE` to a closed local port.
- **A good disc could be refused for mods.** A disc whose whole-file MD5 isn't the redump's, but whose game files
  are untouched 1.02 (a re-dump with other padding), is now accepted. The finished mod disc must still match the
  official hash.
- **The older Linux YouGame sign-in moves once** to the lobby's file (`$XDG_DATA_HOME/Melee Unlocked/
  yougame-signin.bin`, folder 0700), so there is one sign-in, as on Windows.
- **Upstream: `meleevs-native.patch` no longer applied on a fresh checkout (`890fc3e2`).** A stale context line
  stopped `prepare_native_sources.py`. **This bug is still in upstream.** Details and how to check it are in 4.3.
- **`fake_site.py` line endings (`10910614`).** The first commit had converted the YouGame stand-in from CRLF to LF,
  which made the 1.0.71 merge see every line as changed. The merge restored CRLF and kept the 80 lines of new test
  routes on top of upstream's file.

---

## 4. Build and packaging

What changes in the Linux build and release when this is merged, and what to do about each change. Each part ends with a checklist that a person or a coding agent can follow as written. Windows code is not changed: the changes are to the Linux build, the Linux release package and one shared patch file.

A full release was built and packaged this way on Debian 13 (`MeleeUnlocked-1.0.71-linux-x86_64.tar.gz`, 156 MB). It was not uploaded anywhere.

### Summary

| Section | Change | Who it affects | Action needed |
|---|---|---|---|
| 4.1 | The Linux launcher is built with Qt 6 by default | Anyone building Linux, including the WSL step of a Windows release | Install the Qt packages once |
| 4.2 | The release package bundles Qt | The Linux tarball (about 68 MB more unpacked) | None |
| 4.3 | `meleevs-native.patch` applies again on a fresh checkout | Every Source Port build from a fresh checkout, Windows and Linux | Merge the one-line fix |
| 4.4 | The Linux Gecko function list was regenerated on Debian | Linux and macOS builds | Regenerate it on your release machine |
| 4.5 | The old ImGui launcher is kept as a fallback | Linux builds | None; remove it later |

### 4.1 Qt is now needed to build the Linux launcher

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

### 4.2 The release package bundles Qt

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

### 4.3 The game patches apply again on a fresh checkout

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

### 4.4 The Linux Gecko function list was regenerated on Debian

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

### 4.5 The ImGui launcher is kept as a fallback

The old Dear ImGui launcher was rebuilt on the same core and is in `port/linux/launcher/imgui/`; the old
`launcher_linux.cpp` and `launcher_linux_lobby.inl` are deleted. `--launcher-ui imgui` builds it without Qt.
The game's own settings window still uses ImGui, so `full_imgui` stays either way.

The cutover plan in `linux-launcher-qt/10-testing-and-cutover.md` suggests one release with Qt as the default and
ImGui still in the tree, then removing `port/linux/launcher/imgui/`, the zenity and kdialog helpers and the
`MELEE_LAUNCHER_UI` option.

Checklist: none until that release has shipped with no blocking Linux launcher reports.

---

## 5. Effects on Windows

- **Windows code:** none. Every launcher change is under `port/linux/` or in new files. The new `port/app/` headers
  are included only by Linux code and Linux tests. The Windows launcher tests (`port/tests/launcher_*`) are
  untouched. No Windows build was run (no Windows machine was available).
- **Windows Source Port game build:** `meleevs-native.patch` is also applied for the Windows game DLL. The fix makes
  a fresh checkout prepare again; the game code is the same.
- **Windows release process:** `publish_release.ps1` (not in the repository) runs `tools/build_linux_release.sh`
  under WSL. That now builds the Qt launcher, so the WSL machine needs the Qt packages.
- **Test stand-in:** `fake_site.py` gained routes (device sign-in, counts, rooms, players, friends), and its rank
  answer now has YouGame's real shape (an object instead of the text "Unranked"). No test in the repository reads
  the old answer.

---

## 6. Testing

### Automated (all passing on the merged 1.0.71 code)
Nine ctests: `linux_launcher_quick_play`, `linux_launcher_room_directory`, `linux_launcher_watch_directory`,
`linux_launcher_core`, `linux_launcher_skin_palette`, `linux_updater`, `linux_launcher_update`,
`linux_launcher_pages` and `linux_launcher_pages_yougame`.
- **The core test** covers `launcher.ini` both ways (unknown lines kept), the disc check, replay search and hide
  short, mod lookup, the Friends join box, the mod manager, the lobby preview, the sign-in move, languages, links,
  and the Slippi Launcher follow.
- **The page tests** start the launcher with `--screenshot-pages` (offscreen) and check every page drew at scale 1
  and 2, once with preview data and once signed in to the YouGame stand-in.
- **The lobby test:** `tools/yougame_fake/test_linux_lobby.sh` signs in by code against the stand-in, checks the
  lists, the game's lobby view, restore after restart and sign-out.
- **The repository's CI checks** (`.github/workflows/source-checks.yml`) pass locally.
- Built and tested with Qt 6.8.2 (Debian 13) and Qt 6.4.2 (Ubuntu 24.04 container); the ImGui fallback passes 7/7.

### By hand, with real data
- Every page under X11 and Wayland, at 100, 125, 150 and 200 %, and under KDE's KWin (in a container) and a headless
  GNOME Shell at 1.25 and 2.
- The packaged folder on clean Ubuntu 24.04 and Fedora with no Qt installed.
- Updating ImGui to Qt and back through `--update`.
- 40 real replays: listed, sorted, searched, stats read, compressed and uncompressed byte for byte, watched in the
  real game.
- A real Wii U GameCube adapter: the hand, A, B, Start and C-stick scrolling in the real window on GNOME Wayland;
  the hand-off of the adapter to the game and back.
- Links starting the real game, and a second link reaching the open game.

### Not tested
- Side-by-side comparison with Windows screenshots (no Windows machine; `tools/compare_launcher_shots.py` is ready).
- Stats numbers against the Windows launcher.
- Mods "Get" from GitHub; RVZ and NKit drops; Choose skins with a real skin disc.
- Public chat and DMs against the stand-in (it has no chat routes yet).
- The KDE Plasma desktop itself, the Steam Deck, real high-DPI screens.
- Choose version with a real older release (needs GitHub).
- Starting a match from the packaged 1.0.71 release.

---

## 7. Open questions and known gaps for the maintainer

- **What should the Linux Build page hold?** It only has the build pick today. Windows' Build tools are for the
  Static Recomp, which Linux doesn't have.
- **The P2P lobby:** Windows has it switched off (`kPageShown = false` in `launcher_lobby.h`, commit `7f496bca`,
  2026-11-22), so the Qt launcher has no page for it. `core::lobby` stays for the ImGui fallback, which still shows
  it. If it comes back on Windows, Linux needs a page, the character picker (Linux always sends Fox) and "Open to".
- **Not built yet:** the two Classic looks (shown greyed in the Look menu) and the pointer choices; Beta details
  (the invite bar, chat channels with Tab, chat times, `dmstyle=` tabs, the `roomsplit=` drag, `:fox:` icons and
  colour emoji in chat, which show as text).
- **Windows could adopt the shared headers** (`launcher_replay_stats.h`, `launcher_skin_palette.h`,
  `launcher_slippi_accounts.h`) in place of its inline copies, and `launcher_yglobby.cpp` could be split into data
  and drawing. Both need a Windows build.
- **Stock icon cache:** nothing on Linux writes `User/StockIcons/*.rgba` (`host::write_stock_icon_cache` is Windows
  only), so the built-in icons show.
- **The saved sign-in file** is mode 0664 inside a 0700 folder, because Windows' shared file writes it.
- **Cutover:** the plan suggests one release with Qt as the default and ImGui kept, then removing
  `port/linux/launcher/imgui/`, the zenity and kdialog helpers and the `MELEE_LAUNCHER_UI` option.

---

## 8. Checklist for the reviewing agent

- [ ] Confirm no file under `port/app/` that Windows compiles changed: `git diff --stat bae44468 <fork main> -- port/app`
      should list only the three new headers.
- [ ] Read `port/linux/launcher/core/launcher_core.h` and check it includes no platform or UI header.
- [ ] Review the compat changes in `port/linux/compat/` (the only code the Linux game also compiles); both test
      switches must stay behind `MELEE_LAUNCHER_TEST`.
- [ ] Decide on `mu_gecko_functions_linux.inc`: regenerate it on the release machine or keep upstream's.
- [ ] Apply the `meleevs-native.patch` fix upstream, and check a fresh checkout with
      `python tools/prepare_native_sources.py`.
- [ ] Install the Qt packages on the release machine (WSL) before the next release.
- [ ] Build with `python3 tools/build_linux.py --test` and run the nine launcher ctests.
- [ ] Answer the open questions in section 7.
