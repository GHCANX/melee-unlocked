# Linux launcher on Qt: plan

This folder is the plan for replacing the Linux launcher's Dear ImGui front end
(`port/linux/launcher/launcher_linux.cpp`, `launcher_linux_lobby.inl`) with a Qt 6 Widgets front end. The goal is
to match the Windows launcher (`port/app/launcher.cpp` and the `port/app/launcher_*` files) in look and features.

Each file can be read on its own. An agent should get this README, `00-architecture.md` and the one phase file
it is working on.

## Why the work is needed

The Linux launcher has about 1,800 lines and the Windows launcher about 30,000. Linux shares the logic files
(updater, replay parsing, P2P lobby, YouGame bridge, crash zip) but none of the Windows pages. It also looks poor:

- The font it asks for, `ui_sources/gd_melee/kit/SourceSans3-Regular.otf`, is not shipped (only Bold and Black
  are). It falls back to system fonts, or to ImGui's 13 px bitmap font.
- It has no HiDPI scaling, no window icon, and no wordmark. Every button is purple, where Windows keeps the
  accent for PLAY and the selected page.

Qt fixes fonts, HiDPI, Wayland and file dialogs by itself. `QPainter` is close to the Win32 GDI code the Windows
launcher paints with, so its custom-drawn pages can be ported almost call for call.

## Files, in order

| File | What it delivers | Depends on | Effort |
| --- | --- | --- | --- |
| [00-architecture.md](00-architecture.md) | Target structure, rules every phase follows | none | read first |
| [01-core-extraction.md](01-core-extraction.md) | UI-free `launcher_core` pulled out of `launcher_linux.cpp`; ImGui still works on top of it | 00 | 2–3 days |
| [02-qt-scaffold-build-packaging.md](02-qt-scaffold-build-packaging.md) | Qt target in CMake, an empty window, Qt bundled in the release tarball | 01 | 2–3 days |
| [03-shell-theme-rail.md](03-shell-theme-rail.md) | The Brawl Online frame (Windows' default look): sidebar, Online/Friends rail, status line, palette, Melee font, HiDPI, icon | 02 | 1–1.5 weeks |
| [04-play-page.md](04-play-page.md) | Game page (the Classic Play page) and Build page, status line actions, account switching, updates, versions and What's new | 03 | 1 week |
| [05-replays.md](05-replays.md) | Replays: list, sort, queue, live, delete, compress, stats page, timing graph | 03 | 1.5–2 weeks |
| [06-mods.md](06-mods.md) | Mods page with the community catalog (Get, Update, Remove, On/Off) and music packs | 03 | 1.5 weeks |
| [07-lobby.md](07-lobby.md) | YouGame lobby: shared data, Play page lobby, sign-in with a code, friends rail, Spectate, Friends rooms, P2P lobby, the Beta lobby | 03 | 2–3 weeks |
| [08-platform-integration.md](08-platform-integration.md) | Languages, colour picker and looks, `meleeunlocked://` links, desktop entry, custom rail picture, controller and easter egg | 03 | 1 week |
| [09-yougame-webengine-signin.md](09-yougame-webengine-signin.md) | Dropped: no web view on Linux. Sign-in with a YouGame code is in phase 07 | none | none |
| [10-testing-and-cutover.md](10-testing-and-cutover.md) | Tests, screenshot checks, removing the ImGui launcher | all | 2–3 days |

Phases 05, 06, 07 and 08 only depend on 03, so they can run at the same time on separate branches. Each phase
ships as several small pull requests (see "Upstream guidance" below), not one branch per phase.

## Upstream guidance

The maintainer's handoff (`HANDOFF-LINUX-LAUNCHER.md`, 2026-12) sets these, and they override anything older in
this plan:

- **Small pull requests, one area at a time**, each one building and working on its own. Their suggested order
  for the YouGame work is the HTTP or data layer first, then the Play page lobby, then sign-in. Every phase file
  lists its PRs.
- **Share the logic, don't rewrite it.** `launcher_yglobby.cpp` and `launcher_room.cpp` are mostly data and HTTP.
  Both launchers should read the same data the same way. Linux already has WinHTTP on top of libcurl
  (`port/linux/compat/winhttp.h`), so try compiling the shared data code into core through compat before you
  write a new HTTP layer (`00-architecture.md` rule 8). The same goes for the mods catalog and the Slippi
  account list.
- **Linux stays fully native.** No Wine, no Proton and no web view. That is why phase 09 (Qt WebEngine) is
  dropped.
- **Same features, labels and order as Windows**, so one set of help answers covers both.
- **The Windows default look is Brawl Online** (`launcher_skin.cpp`, the default since 2026-11-23): a sidebar with
  Play, Spectate, Game, Replays, Mods and Build, the page, and an Online/Friends rail. The Qt launcher matches it
  first. The Classic looks come later, in phase 08.
- **Testing YouGame without the real service:** run `tools/yougame_fake/fake_site.py`, then start the launcher
  with `MELEE_LAUNCHER_TEST=1 MELEE_YOUGAME_SITE=http://127.0.0.1:<port>`.
- **Test on a real Linux desktop**, X11 and Wayland, with screenshots in every PR.
- **Repo rules:** commit messages in plain English that say what changed for players; no em dashes in
  player-facing text.

What Linux lacks compared with Windows, from that handoff, and the phase that adds it:

| Missing on Linux | Phase |
| --- | --- |
| The YouGame lobby on Play: online count, the three queues with counts, public rooms with Join, the rank card | 07 (frame in 03) |
| Sign in with a YouGame code (device code); today Linux can only take the YouGame app's account | 07 |
| Friends list and Add a friend; the mains picture; the bottom status line (Slippi, YouGame, mods, version) | 07; 03 and 04 |
| The Build page (Source Port, Vanilla; Static Recomp is Windows only) | 04 |
| Looks (themes, colour picker), language, the Mods catalog page | 08, 06 |
| The Beta lobby: party with Invite, Create room with your party, public chat with emoji, DMs, the invite bar | 07 |
| Account switching: click Slippi in the status line for saved accounts, click YouGame for Disconnect | 04 |

## Rules for agents

- Do not change Windows behaviour. Shared files in `port/app/` may be split or refactored, but the Windows build
  and tests must stay green. Run them in CI if you cannot build Windows locally.
- Keep the window-free command lines working at every step: `MeleeUnlocked --play [...]` and
  `MeleeUnlocked --update`. `port/tests/linux_launcher_quick_play_test.py` and
  `port/tests/linux_launcher_update_test.py` cover them.
- Keep `launcher.ini` compatible both ways. Use the same keys as Windows (`port/app/launcher.cpp` `load_ini` and
  `save_ini`), and keep lines you do not understand when you save.
- User-facing wording should match the Windows launcher's English strings, so the `lang/*.txt` translations
  apply.
- The build environment is Ubuntu 24.04 with gcc-14 (see `docs/linux-native-0.9.md`). That ships Qt 6.4.2, so
  do not use any Qt API newer than 6.4.
- Each phase ends with its acceptance checklist ticked and a screenshot of every page it touched, next to the
  matching Windows page. Take Linux screenshots under X11 and Wayland.
- Commit messages say what changed for players, in plain English. No em dashes in player-facing text.
