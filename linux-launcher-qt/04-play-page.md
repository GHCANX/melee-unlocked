# 04. Game page, Build page and the status line

Read `README.md` and `00-architecture.md` first. Needs phase 03 merged.

## Goal

In Brawl Online, the sidebar's Game item opens the Classic Play page as it is, in the look's colours. This phase
ports that page as the **Game page**, with every feature that can work on Linux. It also adds the **Build page**
and the actions behind the status line, including account switching. The YouGame lobby that Brawl Online shows
on its Play page is phase 07. Until 07 lands, the Play page shows the "Play Melee" button and the status line.
When this phase lands, the Qt launcher becomes the default (`MELEE_LAUNCHER_UI=qt`).

PRs: (a) the Game page layout and disc, (b) status line actions and account switching, (c) Versions and What's
new, (d) the Build page and Vanilla.

Reference: `port/app/launcher.cpp`. Read the `status_click` handler passed to `launcher::skin::init`,
`build_name` and `build_menu`, then `play_layout`, `paint_play`, `paint_yougame_line`,
`place_play_children`, `refresh_account_line`, `slippi_accounts`, `choose_version`, `refresh_updater`,
`show_changelog`, `browse`, `set_iso` and `HINT_TEXT`. Also read `port/app/launcher_engine.h` (Vanilla).

## Files

- New: `qt/pages/GamePage.{h,cpp}`, `qt/pages/BuildPage.{h,cpp}`, `qt/widgets/StatusRow.{h,cpp}`, `qt/widgets/SegmentRow.{h,cpp}`,
  `qt/dialogs/VersionsDialog.{h,cpp}`, `qt/dialogs/WhatsNewDialog.{h,cpp}`, `qt/dialogs/SendLogsDialog.{h,cpp}`
- Edit: `core/launcher_core.{h,cpp}` for the new logic below

## Layout (content column x = 212, width 486, Windows units)

1. Label "MELEE NTSC 1.02 DISC IMAGE" (label face, FAINT) at y 32. The ISO field (FIELD, 380×34, 7 px radius) at
   y 58, with a Browse button to its right. Under it, a 20 px line with the disc check result: "Disc image OK"
   or the `verify_iso` reason in WARN.
2. Label "GAME BUILD" at y 102 and a segment row: "Source Port" and "Vanilla". Leave out Static Recomp on Linux,
   since there is no Linux build of it. The selected segment uses the accent gradient. A "not installed" segment
   is muted and cannot be clicked.
3. Status rows from y 210 on a 24 px pitch. Each row is a dot, then DIM text, then optionally a faint " | " and a
   link in TEXT colour. In order:
   - Version: "Version 1.0.67" | "What's new", with a dot colour from the updater state and an inline
     "Update and restart" or "Check for updates" button at the right.
   - Slippi: the account line (two lines when missing, as Windows) with a button at the right: "Get Slippi
     Launcher" when there is no account, otherwise a menu to switch accounts (see below).
   - YouGame: "YouGame: name (code)" | "Connect" or "Disconnect" | "Open YouGame".
   - The "Launch with YouGame extension" checkbox on its own row, aligned to the dot column.
   - Mods: the active mod summary | "Open Mods folder", with "Change look" right-aligned (it opens the accent
     picker from phase 08; hide it until then).
   - In Vanilla, the Slippi and YouGame rows are replaced by "Game's own code only (no UCF, nothing unlocked)".
4. A SEP line, then a two-line note in the small face. It is the keyboard hint (`HINT_TEXT`) normally, the
   no-disc message in WARN when no ISO is set, and the missing-file message when the Source Port is broken.
5. Bottom row of FlatButtons: "Choose version...", "Launcher color" (phase 08), language (phase 08),
   "Send recent game logs", and "Try the Beta lobby" when `launcher::beta::kShips` is true.
6. PLAY: a large AccentButton at the bottom right, "PLAY", or "RUNNING" and disabled while the game runs.

Use absolute geometry from these numbers inside a fixed-size content widget, like Windows, rather than layouts
that drift. In Brawl Online the page sits beside the sidebar (Windows' compact sidebar, `brawl_pages()`
and `g_compact` in `launcher_skin.cpp`); take the offset from there. Wrap the page in a `QScrollArea` so a small window still works.

## Features to add in core

- **Vanilla:** read and write `vanilla=` and `vanillaowncode=` with `launcher::parse_vanilla_line`. Append
  `launcher::vanilla_launch_args()` (split on spaces) in `core::game::play()` only for a plain Play: not for mods,
  lobby matches, watch or replays. Before shipping, check that the Linux `melee_source` accepts
  `--slippi-menus off --vanilla-only [--vanilla-game]`. If it does not, add the flags to the Linux host argument
  parser.
- **Slippi account switcher** (new in 1.0.67 on Windows): clicking Slippi in the status line opens the account
  menu. Port `slippi_accounts`, `slippi_account_keep` and the menu: the saved accounts with the current one ticked
  (or "No Slippi account yet"), "Use the Slippi Launcher's account", "Another account: log in once in the Slippi
  Launcher" (greyed out) and "Show my account". While the game runs, a switch shows "Close the game first: it keeps
  the account it started with." Put the account list in shared code (`port/app`) so both launchers read it the
  same way (upstream guidance).
- **The other status line clicks**, as in the Windows `status_click`: YouGame opens Connect when signed out and
  "Disconnect (switch account)" when signed in; Mods opens the Mods page; the version opens What's new; Update
  runs the updater row's action; language opens the language menu (phase 08).
- **Build page.** The upstream handoff calls it the game build pick: Source Port and Vanilla (Static Recomp is
  Windows only), with the selected build's name shown on Play like `build_name`. On Windows today, the Build page
  item builds the Static Recomp (a Build button, "warm cache" and a log), and the build pick is `build_menu`.
  Ask the maintainer which one the Linux Build page should be before porting. Until then, it holds the build pick
  and a line saying Static Recomp is Windows only.
- **Versions:** a dialog listing `host::updater::releases()` (version, date, Installed or not). It installs older
  releases into `Versions/<v>` with the existing `install_release` and sets `activeversion=`, which then changes
  `game_exe()` and `--sys-dir`. Add the "Update automatically" checkbox (`autoupdate=1`) and honour
  `launcher::reset_saved_version`.
- **What's new:** a dialog with the release notes, using the existing markdown cleanup, in a `QTextBrowser`. It
  opens once by itself on the first start of a new version (`notesseen=`), and from the Version row link.
- **Update prompt:** the same one-time yes/no modal per launch that the ImGui launcher has today.
- **Send logs** moves here from the Help page, as a dialog with a note box and Send. The crash-offer modal after
  a crash stays.
- **Disc:** drag and drop a file onto the window (it runs the Browse path, including RVZ/WIA unpack with a
  progress bar). Read and write the shared ISO path that Windows keeps in `shared_ini_path()`; use
  `$XDG_CONFIG_HOME/MeleeUnlocked/shared.ini` on Linux. Support `cpubuild=` (Auto, AVX2, Compatibility).
- **Replay options** (Save my replays, compressed, replay folder) move to the Replays page, as on Windows.

## As built (2026-12-10)

- **Core** (`core/launcher_core.{h,cpp}`):
  - `launcher.ini` keys in Windows' names and format: `vanilla=1`, `vanillaowncode=1`, `cpubuild=`,
    `activeversion=`, `selectionlauncher=`, `autoupdate=1`, `notesseen=`. `reset_saved_version` is honoured, and an
    unsafe or incomplete version folder is dropped.
  - `core::game::choices` / `set_choices`. Only the plain Play gets `vanilla_launch_args()`. The Linux game reads the
    Vanilla flags already, because `melee_source` uses the shared `port/app/main.cpp` parser.
  - `core::versions`: list, choose (installs into `Versions/<v>-legacy` first, then picks it in `tick()`), and
    `auto_update`. `game_exe()` and `--sys-dir` follow the active version.
  - `cpubuild=` picks the AVX2 or the compatibility build. Windows has no control for it either, so it has no UI.
  - `core::updates::take_notes_prompt` for the one-time What's new.
  - The shared disc in `$XDG_CONFIG_HOME/MeleeUnlocked/shared.ini` (`iso=` only). It is read when this install's
    disc is missing and written on save.
- **Shared:** `port/app/launcher_slippi_accounts.h`, the Slippi account list (keep, list, use, use the Slippi
  Launcher's), with no Win32. Core uses it. Windows still has the same code inline in `launcher.cpp`; switching it
  to the header waits for a Windows build.
- **Qt:**
  - `qt/pages/GamePage.{h,cpp}`: the Game page at Windows' coordinates (`play_layout`, `paint_play`,
    `paint_yougame_line`), with `skin::button` for its buttons. It also holds the Build page. Both sit in a scroll
    area beside the compact sidebar.
  - `qt/Dialogs.{h,cpp}`:
    - What's new.
    - Send recent game logs.
    - The update prompt, with "Install updates automatically from now on". With `autoupdate=1` it installs without
      asking while no game runs.
    - The crash offer.
    - Choose version, Slippi accounts and YouGame, as Windows' popup menus.
    - Browse and dropped files, with Windows' refusal text for a disc that is not 1.02.
  - The status line clicks follow Windows' `status_click`: 0 Slippi menu, 1 Connect or the YouGame menu, 2 Mods,
    3 Choose version, 4 update, 6 extension. Language (5) is phase 08.
- **Linux differences:**
  - GAME BUILD is Source Port and Vanilla. The Static Recomp is Windows only.
  - A missing `melee_source` says to extract the archive again. Linux has no repair download.
  - Language, the look wheel and Change look wait for phase 08.
  - The Build page holds the build pick until the maintainer says what it should be.
  - Windows shrinks the window to 720x480 for the Classic pages. Linux keeps the window size; the page stays at
    Windows' coordinates on the left.
- **Default:** `MELEE_LAUNCHER_UI` and `build_linux.py --launcher-ui` now default to `qt`. `imgui` still builds and
  passes its tests.
- **Dev tool:** `linux-launcher-qt/dev/launcher-only/` builds only the launcher, without `MELEE_PORT_GEN`, plus
  `shot_test`, which renders the window's pages to PNG.

## Acceptance

- [ ] Side-by-side screenshots with the Windows Game page in Brawl Online, under X11 and Wayland: same rows, order,
      spacing within 2 px, same colours. Linux renders under X11 and Wayland are in `screenshots/phase04/`, drawn
      at Windows' coordinates. Still needs Windows screenshots to compare against.
- [ ] Every status line part does what it does on Windows. Switching Slippi accounts works, and is refused while the
      game runs.
- [ ] Every state shows correctly: no disc, bad disc (each `verify_iso` reason), RVZ unpacking, Slippi account
      missing, signed in, several accounts, YouGame connected and not, update available, downloading, up to
      date, check failed, Vanilla on, older version active.
- [ ] Vanilla starts the game with the retail boot. Mods and lobby starts never get the Vanilla flags.
- [ ] Switching to an older version from the dialog, then back to latest, works, and `--play` uses the active
      version.
- [x] `launcher.ini` keys match Windows names exactly (core test, including `engine=` kept as written).
- [x] `MELEE_LAUNCHER_UI` default changed to `qt`.
