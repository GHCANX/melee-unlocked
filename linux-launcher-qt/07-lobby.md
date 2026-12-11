# 07. YouGame lobby, sign-in, friends and the P2P lobby

Read `README.md` and `00-architecture.md` first. Needs phase 03 merged. Can run alongside 05, 06 and 08.
This is the largest phase; it ships as the eight PRs below.

## Goal

Everything YouGame and multiplayer, in the Brawl Online layout that Windows shows by default:

- **Play page:** the online count ("N players in-game"), "Play Melee", the three queues ("Play unranked", "Play
  ranked", "Play 2v2") with their counts, your rank card, public rooms with Join, and "No public rooms right now.
  Create one!" when there are none (`play_page`).
- **Spectate page:** friends' matches to watch (`spectate_page`).
- **Friends rail:** the Online and Friends tabs, players with rank badges and builds, friend requests, Add a friend,
  the player menu (`rail`).
- **Sign in with a YouGame code** (the device-code flow). Today Linux can only take the YouGame app's account.
  The core already has `core::yougame::connect_code()`.
- **Your card:** the mains picture, and picking your mains.
- **Friends rooms** (create, join, watch) and the **P2P peer lobby** that Linux and Windows players share.
- **The Beta lobby** (`launcher_skin_beta.inl`): party with Invite, Create room with your party, public chat with
  emoji, DMs, the invite bar.

This replaces the Linux Friends and Online pages.

Reference: `port/app/launcher_skin.cpp` (`play_page`, `spectate_page`, `rail`, `act`), `launcher_skin_beta.inl`,
`port/app/launcher_yglobby.{h,cpp}` (3,469 lines, GDI painting plus data), `launcher_yglobby_badges.inc`,
`launcher_room.{h,cpp}` (the party room), `launcher_lobby_ui.inl`, `launcher_lobby.{h,cpp}`,
`launcher_lobby_p2p.{h,cpp}`, `launcher_room*.h`, `launcher_friend_reply.h`, `launcher_identity_resolver.h`,
`launcher_match_character.inl`, and the current Linux code in `core/` (`core::friends`, `core::lobby`). For tests:
`tools/yougame_fake/fake_site.py`.

## Pull requests, in this order

Each PR builds and works on its own (upstream guidance in `README.md`).

1. **Shared data layer.** Move the state, polling, YouGame calls, queue and party actions, friends, chat and DM
   logic out of `launcher_yglobby.cpp` into `port/app/launcher_yglobby_data.{h,cpp}`, and the room logic out of
   `launcher_room.cpp` the same way. Windows keeps painting from the same data and must look and behave the same.
   Compile the data files into `melee_launcher_core` with the compat force-include: WinHTTP calls go through
   `port/linux/compat/winhttp.h` on libcurl (`00-architecture.md` rule 8). Only if compat cannot carry them, add
   a small HTTP layer used by both launchers, in its own PR first. Expose snapshots in `launcher_core.h`
   (`core::yglobby::Data`, by value). The `lobbypreview=1` sample data moves too, so Linux can be built and
   screenshotted without a live account.
2. **Play page lobby:** the online count, queues with counts, rank card and public rooms with Join, with the
   Windows empty and error states ("YouGame did not answer...", `status_line()` texts).
3. **Sign in with a YouGame code:** Connect in the status line and on the card starts the device-code flow (open
   yougame.co/link, show the code, poll). Disconnect, and "Disconnect (switch account)" from the status line. Keep
   taking the YouGame app's account when one is there.
4. **Friends rail:** tabs, players, badges (decode `launcher_yglobby_badges.inc` into pixmaps once), friend
   requests, Add a friend, the player right-click menu, and the mains picture on your card.
5. **Spectate page,** with Watch handed to a running game (`hand_watch_to_running_game` on Windows) and the eye
   icon on in-match friends.
6. **Friends rooms:** Create room (private, public), Join with "Friends room code or username" and seats 2, 4 or
   6, with the `select_join` error messages as today; Copy code; Invite. Keep `hand_friends_room_to_game`
   (`User/open-request.json`) when a game runs.
7. **P2P peer lobby:** Go online, players with build and ping, Challenge, Accept, Decline, chat, the invite line.
   Add the character picker (`qt/dialogs/CharacterPicker`) before an accepted match starts; Linux always sends Fox
   today. Save the pick. Add "Open to" (Vanilla, the mod discs from phase 06, a custom ISO), saved as
   `lobbyopen=`, `lobbyiso=` and `lobbyisoname=`. Windows shows this lobby on its Classic Multiplayer Lobby page;
   put it where the Brawl Online look reaches it on Windows.
8. **Beta lobby:** when `launcher::beta::kShips` and `lobbybeta` are on, the party with Invite, Create room with
   your party, public chat with emoji (`:fox:` fighter codes from `chat_wire.h`), DMs as windows or tabs
   (`dmstyle=`), chat times (`chattimes=`), the `roomsplit=` divider and the invite bar.

Remove the Linux-only `linux_lobby_view_json` once the shared `lobby_view_json` covers Linux (it feeds the game's
own lobby view through `launcher::yougame::set_lobby_view`).

## Testing

Test every PR against the local stand-in: run `tools/yougame_fake/fake_site.py`, then start the launcher with
`MELEE_LAUNCHER_TEST=1 MELEE_YOUGAME_SITE=http://127.0.0.1:<port>`. Never use the real service for automated
tests.

## Acceptance

- [ ] With `lobbypreview=1` and with `fake_site.py`, side-by-side screenshots against Windows (X11 and Wayland) show
      the same panels and data on Play, Spectate and the friends rail.
- [ ] Sign-in with a YouGame code works from a fresh install, survives a restart, and Disconnect (switch account)
      signs out.
- [ ] A Linux player and a Windows player on the same version see each other in the P2P lobby, chat, and start
      a Slippi Direct match with the picked characters.
- [ ] Creating, joining and watching a Friends room works from the launcher, both with and without the game
      already running.
- [ ] No UI freeze while YouGame is slow or offline. All network calls stay on worker threads.
- [ ] The game's in-game lobby view still gets data from the launcher (`set_lobby_view`).
- [ ] The Windows launcher builds, looks and behaves the same after the data split.

## As built (2026-12-11)

**Data layer, without a Windows edit.** No Windows compiler is available here, so PR 1's split of
`launcher_yglobby.cpp` was not done. Instead the Windows file compiles unchanged into `melee_launcher_core` with
`core/win_ui/` (no-op stand-ins for the window, GDI and GDI+ names; only the data half runs). `core/yglobby_core.cpp`
is the bridge to `core::yglobby` (plain UTF-8 structs, by value), `core/win_ui/lobby_linux.cpp` provides
`launcher::lobby::saved_mains/save_mains` (`lobby-profile.json`, other fields kept). The party room
(`launcher_room.cpp`) is compiled too, with `launcher::room::init` as Windows wires it (start goes through the UI
tick). The split PR can still be done later from a Windows machine; the Linux side would not change.

**Sign-in.** One sign-in, as on Windows: the lobby's sign-in by code (`launcher_yglobby` device flow) is
`launcher_yougame`'s token source. `core::yougame::connect_code()` drives it and shows the code on the card. A
sign-in saved by the older Linux code flow (`~/.config/melee-unlocked/yougame-signin`) moves once to the lobby's
file (`$XDG_DATA_HOME/Melee Unlocked/yougame-signin.bin`, folder 0700). Connect waits for the start-up restore so
a stale saved sign-in cannot end a new one. Disconnect revokes and removes it.

**Pages.** Play (count, queues, rank card with sparkline, public rooms, code box), Spectate, the friends rail
(tabs, badges, Elo switch, player menu, Add a friend), your card with your main and tier, and the mains grid (up
to three, the first is your picture). Beta (`lobbybeta=1`): the party card on the rail with Invite (a friends menu),
Leave and the leader's Create room; Public rooms beside Chat (public chat with its typing box); Create room
opens the room settings dialog (Privacy, Room size, Password, Mode, Stocks, Items); the player menu adds Invite
to party and Join their party; direct messages open as docked chat windows along the page bottom, with a Join link
on party invites. The game's YouGame page (`set_lobby_view`) now gets the shared `lobby_view_json` (ported from
Windows `launcher.cpp`, same fields), and `linux_lobby_view_json` is gone.

**Tests.**
- `linux_launcher_core_test`: preview data, `lobbypreview` round trip, tiers, mains saved with other fields kept,
  the one-time sign-in move with owner-only permissions. 7/7 ctests on Qt 6.8, Qt 6.4.2 (Ubuntu 24.04) and ImGui.
- `tools/yougame_fake/test_linux_lobby.sh <out> [disc]` (the fake site gained the device flow, counts, rooms,
  players and friends routes, and YouGame's object-shaped rank answer): sign in by code, lists, the game's lobby
  view, restore after restart, sign-out, and with a disc the party (open, invite listed, Start refused alone,
  Leave). A declined sign-in says "Sign-in was declined. Try again."
- Live YouGame, read only: the public count and queues (7 online at the time) render on Play.
- Compat: a test-only loopback redirect (`MELEE_LAUNCHER_TEST` and a `127.0.0.1:PORT` site) lets the lobby's
  HTTPS-on-443 calls reach the plain-HTTP fake. Nothing changes without both.
- Screenshots in `screenshots/phase07/`: preview Play and Spectate (X11, Wayland), live Play, Beta preview, and
  the Beta signed in against the fake (X11, Wayland).

**Not done, for the maintainer.**
- PR 7, the P2P peer lobby: Windows' Brawl Online look has no way to reach the Classic "Multiplayer Lobby" page
  (its nav leaves it out), so Linux follows and adds no page. `core::lobby` stays for the ImGui launcher. The
  character picker and "Open to" wait on where this lobby should live.
- Beta details: the invite bar, chat channels (Tab), chat times, `dmstyle=` tabs, the `roomsplit=` drag, and
  `:fox:` icons and colour emoji in chat (shown as text).
- Public chat and DMs are untested against the fake (it has no chat routes yet).
- The saved sign-in file itself is 0664 inside the 0700 folder (written by the Windows file's stream).
