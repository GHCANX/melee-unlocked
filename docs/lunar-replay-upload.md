# Upload replays to Lunar Melee

Status: **built** on both launchers (Windows, Linux Qt, Linux ImGui). Branch `claude/festive-cerf-8i2yeh`, cut
from upstream `Hero88go/melee-unlocked` `main` at 7058e23 (1.0.99). The branch adds new files and makes small,
additive edits to existing ones, so it merges into upstream cleanly.

Lunar's public upload API answered `503 uploads_closed` while this was built (see
`HANDOFF-LUNAR-UPLOAD-API.md`). The launchers handle that: they keep the queue, say "Lunar Melee uploads are
closed for now" on the Replays page, and try again every 15 minutes. Nothing needs to change when the API opens.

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

### Shared code (header-only)

- `port/app/lunar_upload.h`, namespace `lunar`, no platform code:
  - `sha256_hex`, `crc32`, `store_zip` (a stored, uncompressed zip writer), `slp_finished` (the `.slp` raw
    length is set, so the game has finished writing it), `safe_name`.
  - `parse_answer(http, body, retry_after)`: Lunar's answer as per-file results (`accepted`, `duplicate`,
    `rejected` with reason), or a whole-request outcome (`uploads_closed`, `rate_limited`, `too_large`,
    `storage_busy`, network error...).
  - `class Uploader`: one worker thread, the ledger and the queue. The transport (`Request` → `Reply`) and the
    file reader are injected, so the tests run it against a fake Lunar with a fake clock.
  - `bar_line(status, tx)`: the two lines the Replays page shows (Lunar closed; a run of uploads finished), as
    English templates passed through the launcher's translator.
- `port/app/lunar_upload_http.h`: `lunar::http_send`, the request over WinHTTP in the style of
  `crash_relay_post.h`. On Linux it compiles unchanged through the WinHTTP-over-libcurl layer the Linux core is
  built with.

### The uploader

- **Ledger** `User/lunar-uploads.json`: `clientId` (a UUID v4 made on first run and sent as `X-Client-Id`),
  `replays: sha256 → {state, reason, id, time}` and `paths: path → {sha256, size, mtime}`, so a replay is hashed
  once and a renamed or copied file is still recognised. It is written whole (temp file, then rename).
- **Finding replays.** The worker scans the launcher's replay folders: every 4 s while the game runs, every
  60 s otherwise, and at once when the game closes, the folder changes or the switch is turned on. Files younger
  than 3 s are left for the next scan; a `.slp` whose raw length is still 0 (the game is writing it) waits up to
  2 minutes. `.slpz` files are read with `replay_slpz.h` and sent as plain `.slp`, so the hash is Lunar's.
- **Which folders.** This game's replays only: `replay_folder()` / `replay_dir()`, plus `Replays` beside the
  launcher when the folder was changed. Never `Documents\Slippi` or the unsaved-replays scratch folder.
- **Order.** Manual uploads first, then new matches, then the backlog (oldest first).
- **Batches.** One replay goes as a single `.slp`. Two or more go as one stored zip of up to 100 replays or
  180 MB (under the 200 MB request limit). Entries are named `<sha256 prefix>_<file name>.slp`, so each answer
  is matched back to its file and checked against its `sha256`. One request is in flight at a time, at most one
  every 7.5 s (8 a minute, under Lunar's 10).
- **Answers.** `accepted` → sent; `duplicate` → in Lunar; `rejected` → refused, with its reason, not resent.
  A refused whole zip (`413`, `400 invalid_replay`) is split in half and retried down to single files.
  `Retry-After` is followed on `429` and `503 storage_busy/maintenance`; without one, the wait doubles from 30 s
  to 10 min. `503 uploads_closed` pauses for 15 minutes with the queue kept.
- **Sandbox.** While Lunar answers `"sandbox": true`, nothing is stored there, so those replays are marked
  "checked" and are sent again once a real (non-sandbox) answer is seen.
- **Exit.** The launcher does not wait for an upload in flight; the ledger is only written after an answer, so a
  cut-off request is sent again next time.

### Settings (`launcher.ini`)

- `lunarupload=0`: the switch is **on by default**, so only "off" is written, like `savereplays=0`.
- Windows: `g_lunar_upload` in `load_ini()`/`save_ini()` (`port/app/launcher.cpp`).
- Linux: `ini_extra("lunarupload")` / `set_ini_extra`, the core's store for lines it keeps on save, so
  `core::settings::Options` is unchanged.

### Replays tab

Windows (`port/app/launcher_lunar.inl`, `launcher_replays.inl`, `launcher.cpp`):

- **Upload to Lunar Melee** tick box on the top row (`ID_REPLAY_LUNAR`, `g_replays[17]`).
- Right-click: **Upload to Lunar Melee** when the switch is off, or when an earlier try was refused or failed;
  **In Lunar Melee ✓** or **Uploading to Lunar Melee...** (greyed); **Lunar refused it: reason**; and a checkable
  **Upload to Lunar Melee after each match**.
- A mark after the file name on each card: "Lunar: waiting", "↑ Lunar", "✓ Lunar", "Lunar: checked", "✗ Lunar".
- `lunar_tick()` runs from the window's 500 ms timer: it passes the folders and whether the game runs, repaints
  the list when the worker changed something, and puts `bar_line` on the page's status line.

Linux Qt (`port/linux/launcher/qt/pages/ReplaysPage.*`, `core/lunar_core.cpp`, `launcher_core.*`): the same tick
box (bottom row, right of "Show it as it was played"), menu items and card marks, over a `core::lunar` API
(`auto_upload`, `set_auto_upload`, `upload`, `state`, `reason`, `status`, `busy`).

Linux ImGui fallback (`launcher_imgui.cpp`): a checkbox, a status line, and per row "In Lunar", "Uploading" or an
**Upload** button. It is English-only, like the rest of that fallback.

### Translations

The new strings have `@English = translation` lines at the end of each `lang/*.txt` (de, es, fr, ja, ko, pt-BR,
ru, zh-Hans).

### Privacy and consent (open)

A replay holds both players' connect codes and names. Lunar says the terms for uploading games with other
players are "still being decided". The switch starts on, as asked. A one-time notice before the first upload
("Melee Unlocked uploads your replays to Lunar Melee. Turn this off on the Replays tab.") is **not built**; it
is worth adding before this reaches players.

## Tests

- `port/tests/lunar_upload_test.cpp` (`port_lunar_upload` on Windows, `linux_lunar_upload` on Linux): SHA-256
  vectors, the zip (checked with Python's `zipfile` too), names, answer parsing, backlog zips and ledger reload,
  duplicates and renamed copies, `uploads_closed`, split and backoff, sandbox then real, switch off plus a manual
  upload, new match first, an unfinished recording waiting, refused and unreadable files, and the status lines.
  Run with ASan/UBSan and TSan, as C++17 and C++20.
- `linux_launcher_core_test`: the `lunarupload` setting is saved and read back.
- Tried against the live API: `http_send` gets `503 uploads_closed`, parsed as closed; the Linux launcher with
  two replays queued them, sent one zip, paused, and showed "Lunar Melee uploads are closed for now: 2 replays
  waiting."
- Once the API opens: check `accepted` and `duplicate` end to end with a real replay.

## Keeping the merge into upstream clean

- The base is `upstream/main` (Hero88go/melee-unlocked 7058e23), not this fork's `main`. That leaves out the
  fork's Stage Builder changes.
- The new code is in new files. Edits to upstream files are small additions: `launcher.cpp` (ini, timer,
  WM_COMMAND, WM_DESTROY), `launcher_replays.inl`, `launcher_core.cpp/.h`, `core_internal.h`,
  `ReplaysPage.cpp/.h`, `launcher_imgui.cpp`, `linux_launcher_core_test.cpp`, both `CMakeLists.txt` (one test
  target each, and `lunar_core.cpp` in the Linux core) and `lang/*.txt` (lines at the end).
- `VERSION`, `FORK.md` and the game sources are not touched.
- `git merge-tree --write-tree upstream/main HEAD` reports no conflicts. Rebase onto the latest upstream `main`
  if it has moved.
