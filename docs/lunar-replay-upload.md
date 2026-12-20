# Plan: upload replays to Lunar Melee

Status: **plan, not built yet.** Branch `claude/festive-cerf-8i2yeh`, cut from upstream
`Hero88go/melee-unlocked` `main` at 7058e23 (1.0.99). The branch adds new files and makes small,
additive edits to existing ones, so it merges into upstream cleanly.

## Goal

1. When a match ends, its new `.slp` is uploaded to Lunar Melee (LunarDB) automatically.
2. The Replays tab has an **Upload to Lunar Melee** switch. It starts on.
3. With the switch off, any replay can still be uploaded from its right-click menu.
4. With the switch on, earlier replays that are not in LunarDB yet are queued and uploaded.

## What Lunar offers today (checked 2026-12-19)

| Way in | State | Auth | Usable by the launcher? |
|---|---|---|---|
| Public API `POST https://api.lunarmelee.com/api/uploads` (OpenAPI 1.2.0) | **Switched off.** Answers `503 {"code":"uploads_closed"}`: "The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet." Even when it was on, it was a **sandbox: nothing is stored.** | `X-Client-Id` (a UUID the client makes) | Yes, once it opens. It is built for tools. |
| Website `POST https://lunarmelee.com/api/upload` (what the `/upload` page uses) | **On.** `GET /api/upload-info` answers `{"enabled":true,"open":true,...}`. | A signed-in website session (NextAuth cookie), an account Lunar has `allowed`, and a CAPTCHA check (`/api/upload-human`). Without them the answer is `403`. `/api/upload-known`, the hash check, also needs the session. | **No.** It is not a published API. Using it would mean copying a browser session and getting around the CAPTCHA, which breaks Lunar's purpose for that check and would break whenever the site changes. |

So "uploads are enabled on the site" is true, but only for people signed in in a browser. The API the launcher
could use is closed.

**Decision needed before the network part is built.** I recommend building against the public API (its request
and answer formats are documented and stable) and asking Lunar's operators, through their Discord, for production
upload access or a token for Melee Unlocked. Until it opens, the launcher still queues replays and shows
"Lunar Melee uploads are closed for now" rather than failing over and over.

### Public API contract the launcher uses

- `POST /api/uploads`: the raw file bytes as the body (not multipart), `Content-Type: application/octet-stream`,
  `X-Filename: <name>` (URI-encoded), `X-Client-Id: <uuid>`,
  `User-Agent: MeleeUnlocked/<VERSION> (+https://github.com/Hero88go/melee-unlocked)`.
- `202`: `batchId`, `totals` and one result per replay: `status` (`accepted` | `duplicate` | `rejected`),
  `reason` (`already_in_database`, `invalid_replay`, `too_large`, `no_game_settings`, `unplayable`, ...),
  `sha256`, `existingReplayId`, `warnings`.
- `GET /api/uploads/{batchId}` (60/min): `final`, and batch status `queued_for_review` → `accepted`/`rejected`.
- Limits: 50 MB for each `.slp`. 10 uploads/min per client id, 20/min per address, 100 requests/min overall.
  `429` and `503 storage_busy`/`maintenance` come with `Retry-After`. `503 uploads_closed` means the service is
  closed, not busy.
- Several replays in one request: only as a `.zip` (a multipart form is refused with `415 unsupported_file`).
  A zip may hold up to 100 replays, in any folders, with a 200 MB request body and 512 MB unpacked. It counts as
  **one** upload against the 10/min limit and gets back one result per replay. Server-wide, only 2 uploads are
  checked at once (`Retry-After: 5`).
- A duplicate is decided by SHA-256 of the `.slp` bytes. There is no hash-lookup endpoint. A `duplicate` +
  `already_in_database` answer counts as "already in LunarDB".

## Design

The game is not changed. All the work is in the launchers, which stay open (minimized) during play on both
Windows and Linux. That keeps the game offline-clean and away from upstream's busiest files.

### New files, shared by both launchers (header-only, so neither CMake source list changes)

- `port/app/lunar_upload.h`: one HTTPS request.
  `lunar::UploadResult lunar::upload(const std::vector<uint8_t>& slp, const std::string& name, const std::string& client_id, const std::string& version)`.
  It is WinHTTP, written in the style of `crash_relay_post.h`. On Linux it compiles through the WinHTTP-over-libcurl
  compatibility layer (`port/linux/compat/winhttp.h`) that the Linux core already builds with `-include`.
  Parsing the answer is a separate, pure `lunar::parse_upload_answer(int http, const std::string& body, const std::string& retry_after)` so it can be tested without a network.
- `port/app/lunar_upload_queue.h`: the queue and the record of what was sent.
  - A ledger in `User/lunar-uploads.json`: `sha256 → {state, replayId, batchId, reason, time}`, with states
    `queued | sent | in_lunar | rejected | failed`. A file that is renamed or moved is still recognised, because
    the key is the hash.
  - One worker thread. It reads each replay with `replay_slpz.h` `read_replay`, so a `.slpz` is sent as plain
    `.slp`: then the hash is the one Lunar uses, and the server does not have to unpack anything. It skips files
    over 50 MB and paces itself at 8 uploads/min, under Lunar's 10/min.
  - **Batches.** A single queued replay, which is the usual case after a match, goes as one `.slp`. When two or
    more are waiting (backfill, or several matches that ended during one pause), the worker packs them into one
    zip in memory. It closes a zip at whichever comes first: 100 replays, or 180 MB, safely under the 200 MB
    request limit. The zip is stored, not compressed, by a writer in the style of `launcher_crash_zip.h`
    (header-only, no new library). That keeps the body size equal to the replay sizes, so the 512 MB unpacked limit
    is never reached before the 200 MB one. Entries are named `<sha256-prefix>_<file name>.slp`, so each answer
    in `results` can be matched to its file by name and checked against its `sha256`.
  - Only one zip is in flight at a time, so the launcher never takes both of the server's checking slots.
  - If a whole zip is refused (`413 too_large`, `400 invalid_replay`), it is split in half and each half is
    tried again, down to single files, so one bad file cannot block the rest. A file `rejected` inside a zip is
    marked on its own and is not resent.
  - It follows `Retry-After` on `429` and `503 storage_busy/maintenance`, and backs off from 30 s up to 10 min on
    network errors and `500`. On `503 uploads_closed` it stops and tries again after an hour (or at the next
    launch). The queue is kept.
  - Each launcher gives it callbacks: `wake()` to tell the UI something changed, and `status(text)`.
  - `lunar::Queue::enqueue(path, Priority)`: `manual` and `new_match` go ahead of `backfill`.
- `port/tests/lunar_upload_test.cpp`: tests for the answer parser, the zip packing (100-file and 180 MB cuts,
  names matched back to files, splitting a refused zip) and the ledger: duplicate counts as in LunarDB,
  `uploads_closed` pauses, `Retry-After` is followed, the queue order is right, the JSON survives a save and load,
  and nothing is sent twice.

### Settings (`launcher.ini`)

- `lunarupload=0`: the switch is **on by default**, so only "off" is written. This is the same pattern as
  `savereplays=0`.
- `lunarclient=<uuid v4>`: made the first time an upload is sent, then kept.
- Windows: `load_ini()`/`save_ini()` in `port/app/launcher.cpp`. That `save_ini` drops lines it does not know, so
  both keys go in both functions.
- Linux: `known_ini_line()`, `load_ini()`, `save_ini()` in `port/linux/launcher/core/launcher_core.cpp`, and a new
  field `bool lunar_upload = true;` in `core::settings::Options` (`launcher_core.h`).

### "At the end of a match"

The game writes each `.slp` all at once when the match ends (`write_replay_recording`, `source_host.cpp`), and the
launchers already look for new replays every second while the game runs:

- Windows: `replay_live_tick()` in `launcher_replays.inl`.
- Linux: `live_tick` / `g_live_seen` in `launcher_core.cpp`.

Each new `.slp` there is queued as `new_match`. It waits until the file has kept the same size for 2 s and opens
for reading, then goes. When the game exits (`WM_APP_GAME_DONE`, or `TickResult::game_ended` on Linux), the
replay folder is swept once more, in case the game closed before the 1 s tick saw the last match.

Replays are never queued from the "unsaved replays" temp folder (Save replays off), from a replay being watched,
or from `Documents\Slippi`. Only replays this game recorded are uploaded: the launcher's replay folder
(`replay_folder()` / `replay_dir()`).

(An alternative is a `Mods/Plugins` plugin on `MuPlugin::replay_saved`, which fires the moment the file closes.
It is not used, because it would put the network code in the game.)

### Earlier replays (backfill)

When the launcher starts with the switch on, and whenever the switch is turned on, the result of the Replays
scan (`refresh_replays`) is checked against the ledger. Every replay of ours with no `in_lunar`, `sent` or
`rejected` entry is queued as `backfill`, oldest first, and sent in zips of up to 100. With replays of about
2–5 MB each, a zip holds roughly 40–100 of them, so 1,000 replays need 10–25 requests. That is a few minutes
of requests, and the time really depends on the upload speed: 1,000 replays are about 3 GB. The queue continues
from where it stopped at the next launch. A `duplicate` answer marks the
replay `in_lunar`, so replays Lunar already has cost one request each and are never sent again. (The public
`GET /api/replays` search returns `fileHash`, but it needs a connect code and a date range, so it is not a good
way to check first.)

### Replays tab

Windows (`port/app/launcher_replays.inl`, `launcher.cpp`):

- A third tick box, **Upload to Lunar Melee**, beside **Save replays** (`paint_replay_tick`, `ID_REPLAY_LUNAR`).
  It takes a new slot in `g_replays[]` and a place in `replay_layout()`. The click is handled in WM_COMMAND:
  flip, `save_ini()`, start or pause the queue.
- In `replay_context_menu()`, **Upload to Lunar Melee** appears when the switch is off. If the replay is already
  in Lunar it reads **In Lunar Melee ✓** and is greyed. The new menu text goes through `launcher::lang::txw`.
- `draw_replay_card` shows a small mark next to the favourite star: queued, uploading, in Lunar, or failed. Its
  tooltip gives the reason.
- A new `WM_APP_LUNAR` message, on a WM_APP offset that is free, carries queue changes to the window.

Linux Qt (`port/linux/launcher/qt/pages/ReplaysPage.cpp/.h`, `core/launcher_core.*`):

- `R_LUNAR` in `enum Act` and a `tick_box(...)` next to Save replays. `act()` sets `o.lunar_upload` and calls
  `core::settings::set_options(o)`.
- `context_menu()` gets the same action, using `L10(...)`.
- `core::replays::Row` gets `lunar_state`. A new `core::lunar` namespace has `upload(path)`, `status()` and
  `pending()`. `busy()` stays true while uploads are running.

Linux ImGui fallback (`port/linux/launcher/imgui/launcher_imgui.cpp`): a checkbox, and an **Upload** button on
each row when the switch is off.

### Translations

The new English strings get `@English = translation` lines at the end of each `lang/*.txt`. These are added at
the end of the file, which is what keeps the merge free of conflicts.

### Privacy and consent

A replay holds both players' connect codes and names. Lunar says the terms for uploading games with other
players are "still being decided". You asked for the switch to start on. I suggest that the first time the
launcher would upload, it shows a one-time notice: "Melee Unlocked uploads your replays to Lunar Melee
(lunarmelee.com). Turn this off on the Replays tab." It has **Keep on** and **Turn off** buttons and is
remembered as `lunarnotice=1`. The switch still starts on. Nothing is sent before the notice has been seen once.

## Keeping the merge into upstream clean

- The base is `upstream/main` (Hero88go/melee-unlocked 7058e23), not this fork's `main`. That leaves out the
  fork's Stage Builder changes.
- The new code is in new files (`lunar_upload.h`, `lunar_upload_queue.h`, the test, this document).
- Edits to upstream files are small, separate additions: `launcher.cpp` (ini, WM_COMMAND, game done),
  `launcher_replays.inl`, `launcher_core.cpp/.h`, `ReplaysPage.cpp/.h`, `launcher_imgui.cpp`, both
  `CMakeLists.txt` (one test target each), and `lang/*.txt` (lines at the end).
- `VERSION`, `FORK.md` (fork-only) and the game sources are not touched.
- Before the PR: `git fetch upstream && git merge-tree --write-tree upstream/main HEAD` must report no conflicts.
  Then rebase onto the latest upstream `main` if it has moved.

## Build order

1. `lunar_upload.h`, the answer parser and its tests (network-free).
2. `lunar_upload_queue.h`, the ledger and its tests.
3. Linux core: settings, queue wiring, live tick, sweep after the game, backfill. Tests go in
   `linux_launcher_core_test.cpp`.
4. Qt page: tick box, menu, marks on the cards. ImGui fallback.
5. Windows launcher: the same steps.
6. Translations, the consent notice, a `*_wiring_test.py`.
7. Try against Lunar: today it should answer `uploads_closed` and the launcher should pause. Once access is
   granted, check `accepted`/`duplicate` end to end with a real replay.
