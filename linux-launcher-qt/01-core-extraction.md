# 01. Extract a UI-free launcher core

Read `README.md` and `00-architecture.md` first.

## Goal

Move every piece of logic out of `port/linux/launcher/launcher_linux.cpp` and `launcher_linux_lobby.inl` into
`port/linux/launcher/core/`, behind one header with no Win32, SDL, ImGui or Qt types. The ImGui launcher keeps
working on top of the new core, unchanged for players. This is a refactor, not a feature change.

## Files

- New: `port/linux/launcher/core/launcher_core.h`, `launcher_core.cpp`, `lobby_core.cpp`
- Move: `launcher_linux.cpp` to `port/linux/launcher/imgui/launcher_imgui.cpp`. It keeps only `style()`, the
  `page_*` functions, the modals and the SDL/ImGui main loop. `launcher_linux_lobby.inl` keeps only `page_online_impl`.
- Edit: `port/linux/launcher/CMakeLists.txt`. Add a static library `melee_launcher_core` with the core files and
  the shared sources the launcher compiles today (`launcher_replay_data.cpp`, `launcher_lobby_p2p.cpp`,
  `updater.cpp`, `compat.cpp`, `winhttp_ws.cpp`, `launcher_yougame*.cpp`, `yougame_channel.cpp`, `dht.c`),
  carrying the `-include compat/windows.h` option. `melee_launcher` links it.

## What goes into core

Use the current function names. Group them in namespaces.

| Namespace | From launcher_linux.cpp |
| --- | --- |
| `core::settings` | the state globals (`g_dir`, `g_iso`, replay options, beta, YouGame extension), `load_ini`, `save_ini`, `verify_iso`, `exe_dir` |
| `core::game` | `cpu_has_avx2`, `game_exe`, `game_runnable`, `start_process`, `base_args`, `check_ready`, `play`, `open_settings`, `playing`, the game-exit handling now in the main loop, `start_yougame_older`, `yougame_restart_older` |
| `core::status` | `status`, `status_text`, `host::log`, the log file |
| `core::slippi` | `account_line`, returned as a struct `{ok, name, code, message}` instead of one string |
| `core::replays` | `replay_dir`, `unsaved_replay_dir`, `replay_roots`, `refresh_replays`, `live_spectate_folder`, `replay_start`, the queue, `live_tick`, `live_toggle` |
| `core::crash` | `crash_newer_than_launch`, `send_report`, the crash offer flag |
| `core::mods` | `ModDisc`, `refresh_mods`, `play_mod`, the RVZ/WIA unpack (`start_unpack`, `poll_unpack`, progress) |
| `core::friends` | `current_game_friends_room` (data only, not `game_friends_room_line`), the room list and refresh, `hand_friends_room_to_game`, `start_friends_room`, `linux_lobby_view_json`, the watch-friends poller in `show_yougame_watch` (data only) |
| `core::yougame` | Connect, Disconnect, device-code sign-in, status text, the startup threads in `main()` |
| `core::updates` | thin wrappers over `host::updater`, plus `update_from_command_line` |
| `core::lobby` | `lobby_profile`, `lobby_go_online`, `lobby_command`, `lobby_launches`, chat line state, the lobby character |
| `core` | `init(argc, argv)`, `tick()`, `shutdown()`, `set_wake()`, `run_cli()` (the `--play` and `--update` paths from `main()`) |

Rules for the header:

- Return snapshots by value (`std::vector<ReplayRow>`, `RoomList`, `YouGameState`), never references to globals
  guarded by a mutex.
- No `std::wstring`, `HWND`, `ImVec4` or `ImGui` in signatures. Status colours become an enum
  (`Tone::Ok, Warn, Bad, Dim`).
- Things the ImGui code did inline that are really logic move into core. Examples: the replay filter and
  hide-short rule, the Friends join resolution (`room_directory::select_join` and its error messages), and the
  What's new markdown cleanup.
- Remove the dialog helpers (`choose_file`, `choose_folder`) from core. Core takes a path. The ImGui front end
  keeps its zenity/kdialog helpers until phase 10.

## Steps

1. Create `launcher_core.h` with the API above, implemented by moving code. Do not rewrite logic.
2. Make the ImGui file call the API. It should only lose lines.
3. Add `core::run_cli()` and make the front end's `main()` call it first. It returns `std::optional<int>`: a
   value means exit with that code.
4. Add `core::tick()` holding the per-frame logic now in the main loop. That covers game exit (queue next replay,
   live-watch continue, crash offer, the SIGILL message, `start_yougame_older`), `live_tick`, the lobby tick and
   `poll_unpack`.
5. Add a small unit test, `port/tests/linux_launcher_core_test.cpp`, with a temp folder. Cover the `launcher.ini`
   round trip, unknown-line preservation (new behaviour, see the README rules), `verify_iso` on fake headers,
   and replay filtering.

## Acceptance

- [x] `launcher_core.h` includes no Win32, compat, SDL, GL, ImGui or Qt header. A Qt file can include it without
      the compat force-include. (2026-12-10: only standard headers; compiles alone with `-fsyntax-only -Wall`.)
- [ ] The ImGui launcher builds and behaves the same. Check Play, Replays (watch, queue, live), Mods (unpack an
      RVZ), Friends, Online, Help and Send logs by hand. (2026-12-10: builds with no errors; the window starts and runs,
      and the update check works. The page-by-page check by hand is still to do.)
- [x] `linux_launcher_quick_play`, `linux_launcher_update`, `linux_updater` and the new core test pass under
      `ctest`. (2026-12-10: all six `linux_launcher|linux_updater` tests pass.)
- [x] `launcher.ini` written by the new build loads in 1.0.67, and the reverse. (2026-12-10: an ini with every 1.0.67
      key is loaded and saved again by the new core with no change. An ini saved by the core, including an unknown line,
      gives the same game arguments under `--play` with the 1.0.67 binary and with the new one.)
- [x] The Windows build is untouched. (2026-12-10: the only files changed are under `port/linux/launcher/`, plus
      `port/tests/linux_launcher_core_test.cpp`. The Windows tests were not run on Linux.)
