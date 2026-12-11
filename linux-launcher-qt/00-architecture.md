# 00. Architecture

## Today

```
port/linux/launcher/
  CMakeLists.txt            target melee_launcher -> MeleeUnlocked, links full_imgui, SDL2, GL, GLEW, curl, OpenSSL
  launcher_linux.cpp        everything: state, launcher.ini, ISO check, game process, replays, crash report,
                            mods, Friends rooms, YouGame line, updater UI, ImGui pages, main()
  launcher_linux_lobby.inl  Online page: P2P lobby (launcher::lobby::PeerLobby) drawn with ImGui
```

`launcher_linux.cpp` and the shared files it compiles are built with `-include port/linux/compat/windows.h`
(162 Win32 macros and typedefs). It is built from `port/linux/full/CMakeLists.txt` with
`add_subdirectory(../launcher ...)`, and packaged by `tools/package_linux_release.py`.

## Target

```
port/linux/launcher/
  core/                     UI-free, compiled with the compat force-include
    launcher_core.h         plain C++17 API, includes no Win32, SDL or Qt header
    launcher_core.cpp       logic moved out of launcher_linux.cpp
    lobby_core.cpp          logic moved out of launcher_linux_lobby.inl
  qt/                       Qt 6 Widgets front end, never sees compat/windows.h
    main.cpp                CLI dispatch (--play, --update, links), then QApplication
    MainWindow.{h,cpp}      Brawl Online frame: sidebar + QStackedWidget of pages + Online/Friends rail,
                            status line, modals
    Theme.{h,cpp}           palette (OKLCH from the look colour), fonts, painting helpers
    MeleeText.{h,cpp}       Melee's menu font and button frame from the player's disc, with the Windows fallback
    Sidebar.{h,cpp}         title, nav, Beta switch, your card (mains picture), tools row
    FriendsRail.{h,cpp}     the Online and Friends tabs on the right
    StatusLine.{h,cpp}      Slippi, YouGame, mods, version, update, language: each part clickable
    pages/PlayPage (YouGame lobby), SpectatePage, GamePage (the Classic Play page), ReplaysPage,
          ReplayStatsView, ModsPage, BuildPage
    widgets/AccentButton, StatusRow, SegmentRow, LinkLabel, ColorWheel, ...
    resources.qrc           icon, wordmark, Bailey, fonts
  imgui/                    the current front end, kept until phase 10 removes it
    launcher_imgui.cpp
```

CMake option `MELEE_LAUNCHER_UI` = `qt` (default once phase 04 lands) or `imgui`. Both build the same output name,
`MeleeUnlocked`.

## Rules

1. **Strict layer split.** Only files under `core/` (and the shared `port/app` logic) get
   `-include compat/windows.h`. Qt files include `launcher_core.h` and nothing from `compat/`. The compat header
   defines Win32 names (`BOOL`, `DWORD`, `TRUE`, string macros) that would collide with Qt headers.
2. **Core owns state and threads, UI only reads and requests.** Core keeps its current pattern: detached worker
   threads, a mutex per area, and atomics. The UI calls a request function (`core::play()`, `core::refresh_replays()`)
   and reads snapshots (`core::replays_snapshot()`). Snapshots are copies, so the UI never holds a core mutex
   while painting.
3. **Notification by polling plus a wake-up.** `MainWindow` runs a `QTimer` at 100 ms while something is busy
   (game running, scan, download, live watch) and at 500 ms otherwise. On each tick it calls `core::tick()`,
   which does what the ImGui loop does today (game exit handling, `live_tick`, `g_lobby->tick()`, `poll_unpack`).
   Then it refreshes the visible page. Core also exposes `core::set_wake(std::function<void()>)`, which the UI
   sets to a `QMetaObject::invokeMethod(window, ..., Qt::QueuedConnection)`, so worker threads can ask for an
   immediate repaint. Never touch a `QWidget` from a worker thread.
4. **Hand-drawn where Windows hand-draws.** Sidebar, friends rail, status line, lobby cards, PLAY button, build
   segments, status rows, replay cards and stats are custom `QWidget::paintEvent` code, ported from the matching
   function in `port/app/launcher_skin.cpp` (`sidebar`, `rail`, `play_page`, `status_line_bar`, ...) or the
   `paint_*` functions in `port/app/launcher.cpp`.
   Use stock widgets (`QLineEdit`, `QComboBox`, `QCheckBox`, `QTableView`, `QTextBrowser`) for input and long
   lists, styled through `Theme` and a single application stylesheet.
5. **Sizes in Windows layout units.** Windows lays out in 96-DPI units scaled by `S()`. In Qt, use those same
   numbers as device-independent pixels and let Qt's high-DPI scaling do the rest. Do not multiply by a scale
   factor yourself.
6. **Shared, not copied.** Where Windows logic is useful and has no Win32 calls (`launcher_replay_stats.inl`,
   `launcher_trace_view.cpp`, `launcher_mod_catalog.cpp`, `launcher_room*.h`, `launcher_lang.h`), compile it into
   core as is. Where it is mixed with GDI (`launcher_mods.inl`, `launcher_yglobby.cpp`, `launcher_melee_assets.cpp`),
   move the non-drawing part into a new shared file in `port/app/`, have Windows include that file, and keep
   Windows building.
7. **Native dialogs.** Use `QFileDialog` and `QDesktopServices::openUrl`. Remove the zenity, kdialog and xdg-open
   helpers once nothing calls them.
8. **One way to talk to YouGame.** The shared data files (`launcher_yglobby`, `launcher_room`, the mods catalog,
   the Slippi account list) call WinHTTP. On Linux, `port/linux/compat/winhttp.h` implements WinHTTP over libcurl,
   so compile those files into core with the compat force-include, the same way `launcher_yougame.cpp` and
   `updater.cpp` are compiled today. Write a separate HTTP layer only if compat cannot carry a file. In that case
   make the layer its own PR, used by both launchers, with Windows behaviour unchanged.
9. **No web view.** Linux stays native: no Qt WebEngine, WebKitGTK, Wine or Proton (upstream guidance in
   `README.md`). YouGame sign-in uses the device code.

## Qt modules and licensing

- Qt 6 `Core`, `Gui`, `Widgets`, `Network` (Network is optional; core already uses libcurl), and `Svg` for icons.
  Never `WebEngineWidgets` (rule 9).
- Qt is under the LGPLv3. The project is GPL-2.0-or-later, which can combine with LGPLv3. Link Qt dynamically,
  ship its libraries as separate `.so` files in `lib/`, and ship Qt's license texts. Do not static-link Qt.

## Palette

The Brawl Online look (the default) makes its palette from one colour, `skincolor=` (Melee blue by default), using
the OKLCH rules in `palette()` and `oklch_of()` in `port/app/launcher_skin.cpp`. Port that maths to a plain
`struct Rgb` in a shared header, the same way phase 03 does for `launcher_theme.h`. The pages Brawl Online opens
as they are (Game, Replays, Mods, Build) take their colours from `launcher::skin::look()`.

The Classic palette below is for the Classic looks (phase 08), from `port/app/launcher.cpp`:

| Name | Value | Use |
| --- | --- | --- |
| CONTENT_TOP / BOT | #171F30 / #111825 | content background, vertical gradient |
| RAIL_TOP / BOT | #0B111E / #131B2C | rail gradient |
| DIVIDER / SEP | #27314A / #222B42 | rail edge, section separators |
| TEXT / DIM / FAINT | #E7ECF5 / #8D9BB5 / #66748E | text levels |
| FIELD / FIELD_BORDER | #0E1522 / #2B3652 | inputs |
| BTN / BTN_BORDER / BTN_DOWN | #212B42 / #35415F / #182134 | ordinary buttons |
| NAV_ON / NAV_HOT | #1F2A40 / #182134 | selected and hovered rail item |
| LOG_BG / LOG_TEXT | #0A0F1A / #9FB4CE | log panes |
| ACCENT | RGB(142,84,239), `launcher_theme.h` | PLAY, selected bar, focus, checked boxes |
| OK / WARN / BAD | #5AC88A / #E5A84A / #E06B5B | status dots |

Accent shades (top, bottom, pressed, glow, on-accent text) and the "tint all" surfaces come from
`port/app/launcher_theme.h`. Phase 03 makes that header usable without `COLORREF`.
