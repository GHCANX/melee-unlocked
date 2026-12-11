# 10. Testing and cutover

Read `README.md` and `00-architecture.md` first. Runs throughout; the cutover steps run after phases 04 to 08.

## Tests to keep green at every phase

- `port/tests/linux_launcher_quick_play_test.py` (window-free `--play`)
- `port/tests/linux_launcher_update_test.py` (window-free `--update` against a local stand-in release)
- `linux_updater`, `linux_launcher_room_directory`, `linux_launcher_watch_directory` (ctest targets in
  `port/linux/launcher/CMakeLists.txt`)
- All Windows launcher tests in `port/tests/launcher_*`, since phases 03, 05, 06, 07 and 08 touch shared files.

## Tests to add

1. **Core unit test** (phase 01): `launcher.ini` round trip with Windows keys, keeping unknown lines, `verify_iso`
   cases, replay filter and sort, Friends join resolution.
2. **Offscreen UI smoke test:** start `MeleeUnlocked --screenshot-pages <dir>` with `QT_QPA_PLATFORM=offscreen`
   and a fixture install folder (fake ISO header, sample replays, `lobbypreview=1`). It opens each page, waits
   for the worker threads, saves `QWidget::grab()` PNGs at scale 1 and 2, and exits. Register it as a ctest. The
   flag only exists when the environment variable `MELEE_LAUNCHER_TEST=1` is set, like the Windows test hooks.
3. **Visual comparison:** a script, `tools/compare_launcher_shots.py`, that puts the Linux PNGs next to the
   Windows `capture_test_client` captures in one HTML page for review. This is for human review, not
   pixel-exact asserts.
4. **Replay stats fixture** (phase 05) and **mod install test** with a local stand-in release (phase 06).
5. **YouGame pages against the stand-in** (phase 07): a ctest that starts `tools/yougame_fake/fake_site.py` on a
   free port, runs the launcher with `MELEE_LAUNCHER_TEST=1 MELEE_YOUGAME_SITE=http://127.0.0.1:<port>` and
   `QT_QPA_PLATFORM=offscreen`, and checks the Play page lobby, the friends rail, sign-in with a code and Join.
   Never point tests at the real service.

## Manual checklist before cutover

- [ ] Every PR has Linux screenshots under X11 and Wayland (upstream guidance).
- [ ] Ubuntu 24.04 GNOME (Wayland), Kubuntu or Fedora KDE (Wayland), an X11 session, Steam Deck desktop mode
      and Steam Game Mode (`--play` and the window).
- [ ] 100%, 125%, 150% and 200% scaling.
- [ ] A clean unpack of the release tarball on a machine with no Qt or dev packages.
- [ ] Update from the last ImGui release to the first Qt release through the in-app updater, and the reverse
      rollback through Choose version.
- [ ] Every page at its Windows size, in English and one CJK language.

## Cutover

1. Ship one release with `MELEE_LAUNCHER_UI=qt` as default and the ImGui build still in the tree, so a fallback
   build is one flag away. The release script, `tools/build_linux_release.sh`, calls `tools/build_linux.py`
   without `--launcher-ui`, so change that script's default to `qt` (or pass the flag in the script), and install
   the Qt packages on the release machine and in CI.
2. After a release with no blocking Linux launcher reports, delete `port/linux/launcher/imgui/`, the zenity and
   kdialog helpers, the `MELEE_LAUNCHER_UI` option, and the launcher's use of `full_imgui` (the game's settings
   window still uses ImGui, so `full_imgui` stays).
3. Update `port/linux/README.txt`, the player README text in `tools/package_linux_release.py` (page names,
   Qt runtime notes, `QT_QPA_PLATFORM`), and `docs/linux-native-0.9.md`.
4. Remove the "Windows only" or "not ported" notes that no longer apply.
5. Commit messages and release notes say what changed for players, in plain English, with no em dashes.

## As built (2026-12-11)

**Tests added.**
- `MeleeUnlocked --screenshot-pages <dir>` (`qt/ScreenshotPages.cpp`, only with `MELEE_LAUNCHER_TEST=1`): each
  page at scale 1 and 2, `summary.json` with what each page drew (distinct colours), the YouGame state and the
  lobby's counts; exit 1 when a page is blank. `MELEE_LAUNCHER_TEST_SIGNIN=1` signs in by code first.
- `port/tests/linux_launcher_pages_test.py`, two ctests on the Qt build: `linux_launcher_pages` (preview lobby) and
  `linux_launcher_pages_yougame` (starts `tools/yougame_fake/fake_site.py` on a free port, signs in by code as the
  stand-in player, checks you, the friends and the public room). Both offscreen, the updater pointed at a closed
  local port, a fixture folder that keeps an unknown `launcher.ini` line. Join is not clicked here (it starts the
  game); the lobby probe test covers the party and joins.
- `tools/compare_launcher_shots.py <linux> <windows> <out.html>`: renders paired by page name for review by eye.
  There are no Windows captures on this machine, so it was run on two Linux render sets.
- Test runs never open a browser: under `MELEE_LAUNCHER_TEST` the shared `ShellExecute` stand-in logs web addresses
  instead (the sign-in by code opened the stand-in's link page before).

Results: 9/9 ctests on Qt 6.8 and on Qt 6.4.2 (Ubuntu 24.04 container, offscreen), 7/7 on ImGui. Screenshots of
the smoke test in `screenshots/phase10/` (stand-in and preview data only).

**Real data** (a copy of the 1.0.67 Linux release with the Qt launcher in place of its own, without the player's
`User/`, settings or logs; the player's disc; 40 of their Slippi replays, copied):
- Every page on X11 and Wayland; Replays lists and reads all 40; 20XX TE installs from the real `.gci` and shows
  on; Akaneia is refused with the disk space message (the test drive had 815 MB, it needs 2.3 GB), correctly.
- `meleeunlocked://play/friends` starts the real game; a second link reaches the open launcher and, with the game
  running (also one started by `--play`), is written to `User/open-request.json` with no second game. The game
  reads that file only outside its Friends lobby and when a launcher started it, so its side was not shown here.
- Those renders show real connect codes and are not in the repository.

**Cutover status.**
- Step 1: `tools/build_linux.py` already defaults to `--launcher-ui qt`.
- Step 3 (docs): `port/linux/README.txt` describes `core/`, `qt/` and `imgui/`; the player README
  (`tools/package_linux_release.py`) gained the applications menu and links, controllers in the launcher, and the
  CJK font note.
- Step 2 waits for a release with no blocking Linux launcher reports. Step 5 is for whoever commits.

**Second pass (same day).**
- **The game's side of a link:** with the launcher signed in to the YouGame stand-in, `meleeunlocked://play/friends`
  starts the game and a second `meleeunlocked://play/unranked` is read by it ("open mode: a Play link for unranked
  reached this game"), one game only. The game reads `User/open-request.json` only when a signed-in launcher
  started it (the YouGame bridge), which the first pass did not have.
- **Keyboard egg code:** passes on Wayland and offscreen (`SHOT_PAD=1`: the arrows then B A add Bailey, window
  active). On X11 it was tested with real key events: the launcher on a nested X server (Xephyr, no window
  manager) and XTest typing the code; B A brings Bailey, A B Walter, Esc clears them
  (`screenshots/phase10/x11-xephyr-egg-keyboard-*.png`). The arrows also step through the sidebar while typing it
  (Play to Game here); not checked against Windows. Inside GNOME's X11 the harness window is never made active.
- **Replays on real data** (`dev/launcher-only/replay_probe`, 40 of the player's replays): all listed with players,
  stage and length; sort, hide short and search; stats of a real match (kills, damage, openings, punishes,
  L-cancels, inputs); compress all then uncompress all, 40 of 40, byte for byte the same as the originals; the
  queue; Watch Replay plays it in the real game to "playback finished".
- **Every page at 125, 150 and 200 %** (`QT_SCALE_FACTOR`, Wayland and X11, the real install): all draw;
  `--screenshot-pages` now also saves `<page>@screen.png` at the window's own scale.
- **Clean machines:** a release folder made by `tools/package_linux_release.py` from the 1.0.67 game files and the
  Qt 6.4.2 launcher (161 libraries, 21 Qt plugins; the packager's own last steps need the Lab packs, which are not
  on this machine, so the rest of the folder came from the 1.0.67 release). On `ubuntu:24.04` and `fedora` images
  with no Qt: no missing libraries, every page draws under Wayland and X11 (the desktop's own displays).
- **ImGui to Qt and back through the updater:** an installed 1.0.67 (ImGui) folder runs `MeleeUnlocked --update`
  against a stand-in for GitHub's release API and gets that Qt package; then the Qt folder updates to an ImGui
  package. Both: digest checked, copied in, restarted, the player's files kept, nothing left over, the launcher in
  place runs with its bundled libraries. Going back to ImGui leaves `qt.conf` and `lib/qt/` behind (unused).
  The Play page's "Choose version" (an older game beside this one, in `Versions/`) needs GitHub and was not run.
- **Test runs no longer reach yougame.co:** the Play page loads the lobby's public counts even signed out, and
  `MELEE_LAUNCHER_TEST_NO_API` only covers the mods catalog, so earlier test runs asked yougame.co for the count
  (read only, no account). `--screenshot-pages` and `shot_test` now default `MELEE_YOUGAME_SITE` to a closed local
  port, and the smoke test sets it.
- **Screenshots:** phase 05's are redone from neutral copies of real replays (names and codes swapped for
  same-length stand-ins, nothing else changed). An OCR scan of all 68 screenshots found the player's Slippi code
  in seven from phases 03 and 04 (the status bar and the Game page); that text is covered. A second scan finds none.

- **A real compositor at 200 % and 125 %:** a headless GNOME Shell 48 (own D-Bus session and settings, a 2560x1440
  virtual monitor) set to scale 2.0 and, with fractional scaling on in its own settings, 1.25 through `gdctl`.
  Qt took the compositor's scale by itself (no `QT_SCALE_FACTOR`); every page drew, sharp, nothing cut off
  (`screenshots/phase10/wl-gnome-headless-*-play.png`).

- Real adapter: a Wii U GameCube adapter (057e:0337) with a controller in a port, read through the launcher's own
  `core::pad` code by `dev/launcher-only/pad_probe.cpp`. The adapter opens over native USB (interface 0, endpoints
  82/01), the port reports a controller in every read, `set_active(false)` lets it go and it opens again (the
  hand-off to the game). A raw libusb read of the same adapter agrees: port 1 reports a wired controller (status
  0x14), sticks at exactly 0x80 (centre), no buttons; ports 2 to 4 are empty. The probe saw the same over 10 minutes
  (73,750 reads) while nobody pressed anything. Then a person pressed: the probe read A, B, Start and all four D-pad
  directions, and both sticks to full range (|x|, |y|, |c| up to 1.00) through `core::pad`.
- Real controller in the real window (GNOME, Wayland): with `MELEE_LAUNCHER_TEST_PADLOG` the launcher logged each
  press with the hand's place and saved the window after each A. The hand drew over the window, the stick moved it,
  and A on the side list opened Build, Replays and the other pages (`screenshots/phase10/wl-gnome-real-adapter-hand-
  build.png`); B went to the window as Escape (22 A presses and a B in the log; Start was read by the probe but not
  pressed in the window). While the probe still held the adapter the launcher said LIBUSB_ERROR_BUSY with the udev
  hint; once the probe let go, the window opened it. The player confirmed it works.
- Hand-off to a game on the real adapter (`dev/handoff/`: the launcher in Xephyr given focus by `xfocus.c`, a
  process named `melee_source` standing in for the game): in front, the launcher held the adapter; 0.48 s after the
  game started it had let go (the check runs twice a second), and the probe, in the game's place, opened it; 0.11 s
  after the game ended the launcher held it again.
- Start and C-stick in the window (2026-12-11, real Wii U adapter, same Xephyr setup, `MELEE_LAUNCHER_TEST_PADLOG`):
  the player went to Replays with A and pushed the C-stick over the list (55 scroll steps on the list viewport), then
  pressed A on a card: it opened the Stats view for replay 21 of 201, so the list had scrolled. Start reached the
  window four times (sent as Enter). Not shown on screen: a visible action from Start alone.
- KDE: KWin 5.27.11 (Ubuntu 24.04, `dev/kwin/`: its Dockerfile, `kwin.sh` for a headless virtual output with
  Xwayland, `launch.sh`) with the Qt 6.4.2 build, `--screenshot-pages` at scale 1, 1.25 and 2 on native Wayland and
  on X11 through Xwayland: all six pages drew (401 colours), the preview lobby showed, `launcher.ini` kept its unknown
  line. Wayland at 2 draws at 2x (2528x1422); at 1.25 Qt 6.4 asks for 2 and KWin scales it down (Qt 6.4 has no
  fractional scale). On X11 KWin managed the window (focused, centred, no frame, as designed). X11 at 2 drew at 1x
  because nothing set `Xft.dpi` (a Plasma session sets it when X11 apps scale themselves). Not covered: the Plasma
  shell (panel, the applications menu entry, notifications); KWin needed `/tmp/.X11-unix`, its own name without the
  file capability, and Xwayland `-shm` (glamor crashed on the virtual output) in the container
  (`screenshots/phase10/kde-kwin-*.png`).

**Still needs a person:** the Plasma shell itself, and the Steam Deck (desktop and Game Mode).
