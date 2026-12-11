# 05. Replays (the Replay Viewer page)

Read `README.md` and `00-architecture.md` first. Needs phase 03 merged. Can run alongside 06, 07 and 08.

## Goal

The Replay Viewer page matches Windows: a card list with stock icons, search, sort, queue, Watch live, file
actions, compression, and the Slippi-style stats page with the network and timing graph.

Reference: `port/app/launcher_replays.inl` (note: the file contains non-UTF-8 bytes; read it with `grep -a` or
an editor that keeps them), `launcher_replay_stats.inl`, `launcher_replay_lag.inl`, `launcher_trace_view.{h,cpp}`,
`launcher_replay_data.{h,cpp}`, `replay_slpz.h`, `replay_exit.h`.

## Files

- New: `qt/pages/ReplaysPage.{h,cpp}`, `qt/pages/ReplayStatsView.{h,cpp}`, `qt/widgets/ReplayCardDelegate.{h,cpp}`,
  `qt/widgets/TraceGraph.{h,cpp}`, `qt/models/ReplayListModel.{h,cpp}`
- New shared file: `port/app/launcher_replay_stats.h`. Wrap `launcher_replay_stats.inl` and
  `launcher_replay_lag.inl` in a header with a plain API: `Stats compute(const fs::path&)` returning per-player
  tables. Windows keeps including the `.inl` files where it does today.
- Edit: `core/` replays area. Add sort, delete, compress and stats requests. Add `launcher_trace_view.cpp` and the
  stats header to `melee_launcher_core`.

## Steps

1. **Model and list.** `ReplayListModel` (a `QAbstractListModel`) over `core::replays::snapshot()`. Show it in a
   `QListView` with a custom delegate that paints cards like Windows: date, players with character stock icons
   and connect codes, the winner marked, stage, length. Use uniform item sizes so 2,000 replays scroll smoothly.
2. **Stock icons.** Load `User/StockIcons/<character>-<costume>.rgba`, written by the game (see the comment at
   `launcher_replays.inl` line 84), and fall back to the built-in character name when the file is missing. Cache
   them as `QPixmap`.
3. **Toolbar**, in Windows wording: Watch live or Stop watching live, Refresh, Open replay..., Watch queue (n),
   Clear queue, Sort: Most recent / Least recent / Longest game / Shortest game (`replaysort=` 0–3, saved), the
   search box ("Search players, characters, stages, files"), Hide short games, Show it as it was played.
4. **Replay settings block** (moved from Play): Save replays, Keep replays compressed (.slpz), Replay folder with
   Choose folder... and "Use the Replays folder next to the launcher", Compress all replays now (.slpz) and
   Uncompress all replays now (.slp). These run on a worker thread with progress and a "Sure?" confirmation.
5. **Per-replay actions**, in the context menu and on the card: Watch Replay, Queue or Unqueue, Stats,
   Show in folder (`QDesktopServices` on the folder; select the file through the
   `org.freedesktop.FileManager1` D-Bus `ShowItems` call when available), Uncompress this replay (.slp), and
   Delete (to the Recycle Bin). On Linux, delete to the trash with the freedesktop trash spec, or `gio trash`
   when present. Never unlink directly.
6. **Empty and loading states** with the Windows text: "Loading replays...", "No replays yet" with "Play a match
   or browse for a .slp file.", "No replays match" with "Try another search, or untick Hide short games."
7. **Queue messages:** "Watching {index} of {count}: {file}", and "Queue finished. Skipped {count}: {reason}".
8. **Stats page** (`ReplayStatsView`, shown in place of the list, with a Back button). Compute on a worker
   thread ("Reading the match..."). Tabs or sections: Overall, Offense, Defense, Neutral, General, with the
   Windows rows: Openings / Kill, Damage Done, Opening Conversion Rate, Neutral Wins, Counter Hits, Beneficial
   Trades, Inputs / Minute, Digital Inputs / Minute, L-Cancel Success Rate, Actions (Roll / Air Dodge / Spot
   Dodge), the kills table (Kill Move, Percent, Opening, Direction), and conversions. Show "Detailed stats are
   shown for one-on-one matches." for other games, and "This file has no readable match data." on a parse
   failure.
9. **Network and timing graph** (`TraceGraph`, painted with `QPainter`) when a `.trace` file sits next to the
   replay: Ping (top 200 ms), Rollback (top 7), Frame (top 50 ms), with hover inspection of a time range
   ("Move over the graph to inspect a time range.").

## As built

The plan above came before the Windows page was read closely. Where they differ, the build follows Windows
(`launcher_replays.inl`):

- **Files.** One page file, `qt/pages/ReplaysPage.{h,cpp}`: `ReplayList` (the cards, a painted
  `QAbstractScrollArea`, rows 84 high, so 2,000 replays scroll without a model), `StatsPanel` (the stats view and
  the network graph) and `ReplaysPage` (toolbar, buttons, empty state, menus). No separate model, delegate or
  graph widget files.
- **Shared header.** `port/app/launcher_replay_stats.h` holds the page's plain rules: the search words, "Hide
  short games" (a length not read yet is never hidden), the length sorts (unknown lengths last), the m:ss
  clocks, the Overall rows with the better value marked, and the port and stage colours. The stats themselves
  already came from `launcher::replay::inspect(path, true)`, so no `compute()` wrapper was needed. Windows keeps
  its own copy in the `.inl` for now.
- **Core.** `launcher_trace_view.cpp` and `net_trace_read.cpp` are in `melee_launcher_core`. New `core::replays`
  calls: `snapshot(filter, hide_short, sort)` with each player for the cards, `total`, `browse`, `remove` (gio
  trash, else the freedesktop trash; the `.trace` goes too), `uncompress`, `start_batch` / `cancel_batch` /
  `batch` (compress or uncompress all on a worker thread), `load_stats` / `stats` (the match and its `.trace`,
  read on a worker thread), `has_trace`, `clear_queue`, `show_in_folder` (FileManager1 `ShowItems`, else the
  folder). Queue and live messages use the Windows words.
- **Toolbar, as Windows has it.** "Browse..." (the dialog is titled "Open replay"), Refresh, Save replays, Watch
  live, Watch Replay, Clear queue, Watch queue (n), Sort, the search box, Hide short games, and "Show it as it was
  played (uses the .trace file)". There is no replay settings block on Windows: "Replay folder..." (top right)
  opens Choose folder... / Open <folder> / Use the Replays folder next to the launcher, and the compression
  actions live in the card's right-click menu. Windows asks no "Sure?" before Compress all, so neither does this.
- **Cards.** Stock icons, connect-code pills in port colours, the winner's crown, date, length, stage, file name;
  Delete (armed: "Sure?"), the queue badge with its place number, Stats, Watch. A click on the card opens Stats.
  Stock icons: `User/StockIcons/<character>-<costume>.rgba` when present, else the launcher's own icons
  (`port/app/stock_icons`, built in). Nothing on Linux writes the `.rgba` files yet (`host::write_stock_icon_cache`
  is Windows only), so the built-in icons show today.
- **Linux wording.** "Delete (to the Trash)" for Windows' "Delete (to the Recycle Bin)". New on Linux: the batch
  progress in the status line ("Compressing replays: 3 of 40") and "Stop compressing" in the menu while it runs,
  since Windows shows neither.

## Acceptance

- [ ] Same replay set, order and filtering as Windows on one shared folder, including the Slippi Launcher's
      `rootSlpPath` and `~/Slippi`. Search, hide-short and sort follow the Windows rules in the shared header;
      not compared side by side.
- [ ] For three reference replays (a singles game, a doubles game and a `.slpz`), the stats match the Windows
      launcher's numbers exactly. Save these as a test fixture: `port/tests/launcher_replay_stats_linux_test.cpp`
      runs `compute()` and compares the results.
- [ ] Delete goes to the trash and can be restored from the file manager. The core test checks the move to the
      trash; restoring from a file manager not tried.
- [ ] Compress and uncompress all on 500 replays keep the UI responsive and can be cancelled. Runs on a worker
      thread with "Stop compressing"; not timed on 500 files.
- [ ] Watch live, the queue, and "as it was played" behave as on the ImGui launcher (no regressions).
- [ ] Screenshots of the list, stats and graph next to Windows. Linux renders are in `screenshots/phase05/`
      (X11 and Wayland; the graph from a generated `.trace`); no Windows captures to compare with here. Redone
      (2026-12-11) from neutral copies of real replays: names and connect codes swapped, nothing else changed.
