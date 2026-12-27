# What this fork adds to Melee Unlocked

GHCANX/melee-unlocked is [Hero88go/melee-unlocked](https://github.com/Hero88go/melee-unlocked) plus the features below.
Upstream has since merged the Stage Builder (its moving parts and extra base stages too), MP4 export, the F1 settings
translations, the AppImage, Lunar Melee uploads and the Linux launcher's chat, wide-window layout and Leaderboard page,
so those are no longer fork changes: `main` carries upstream's version of them. To see the exact difference, compare `main` with the upstream commit it last merged:
`git diff --stat $(git merge-base upstream/main main) main`.

Update this list in the same pull request that adds, upstreams or drops a feature. Keep edits to upstream's files small
and put new code in new files, so syncs stay clean.

## Features

| Feature | Main files | More |
|---|---|---|
| **Highlights** on the Replays page (both launchers): combos, kills, zero-to-deaths and edgeguards of every two-player game, with filters. Watch starts at the moment, Export clip renders only the highlight | `port/app/launcher_highlights.h`, `launcher_replays.inl`, `port/runtime/host/replay_control.*`, `port/linux/launcher/qt/pages/ReplaysPage.*` | Cache: `User/highlights-cache.json`. Flags: `--replay-start-frame`, `--replay-end-frame`. Settings: `hl*=` in `launcher.ini`. Upstream's Lunar Melee tick box sits in this view's top row |
| **Custom stages view** on the Mods page (both launchers): get, update and remove the curated stages | `stages-catalog.json`, `stages/`, `port/app/launcher_stage_catalog.h`, `launcher_mods.inl`, `port/linux/launcher/core/mods_core.cpp`, `qt/pages/ModsPage.*`, `tools/check_stages_catalog.py` | The launcher downloads from this repository's `main`; the packagers install every listed stage |
| **Default custom stages**: 19 stages (13 physics stages and six themed ones), installed with the release | `stages/*.sbstage` | Upstream has older versions of the module behaviours they need, and ships no stages. Sources are melee-stagebuilder's `examples/` |
| **Custom stages play as their file says**: their own start points (up to 6 players), respawn and item points, blast lines and camera, at the size they were drawn. Reworked craters, quicksand, portals, vines, barrels, towers and Gravity Flip; new lava, water and ram behaviours | `sourceport/game/mexstages/stagebuilder/`, `stagebuilder_fork/sb_spawn.c`, `sourceport/patches/stagebuilder-native.patch` | [docs/stage-builder.md](docs/stage-builder.md) |
| **More base stages in the release**: Dream Land, Yoshi's Story and Fountain of Dreams, and the Dream Land template | `stagebuilder_fork/sb_base.c` (their paths), `sb_editor.c` (`SB_PRESETS_SHOWN`), `tools/build_stagebuilder_kit.py`, `tools/package_linux_release.py` | Upstream has the code, but offers them only once their files are in `Mods/StageBuilder/library/bases`. [docs/stage-builder.md](docs/stage-builder.md) |
| **Enable Custom Stages** (both launchers): Direct Matches, Matches + Replays or Disable, in place of upstream's Opponent stages switch | `port/app/launcher_custom_stages.h`, `launcher.cpp`, `launcher_skin.cpp`, `port/linux/launcher/` (`core/launcher_core.cpp`, `qt/Sidebar.cpp`, `qt/MainWindow.cpp`) | On by default for matches, where upstream's is off. Same `launcher.ini` key |
| **Custom stages in replays and live broadcasts**: a replay and its live copies carry the custom stage itself, so Watch, Export and Watch live play it there without the stage file, once **Enable Custom Stages** is on Matches + Replays | `stagebuilder_fork/sb_replay.c`, `sb_online.c`, `port/runtime/hle/sb_replay_stage.h`, `sourceport/game/shim/mu_record_start.inc`, `mu_replay.c`, `port/app/launcher_replay_data.*` | [docs/stage-builder.md](docs/stage-builder.md) |
| **In-game text in the player's language**: Esc menu, Practice menu, chat. The launcher's language picker also sets the game's own language (Japanese or English) | `port/runtime/gx/pc_settings_lang.h`, `practice_menu.*`, `chat_overlay.cpp`, `pc_settings.cpp`, `port/runtime/host/host.cpp`, `lang/pc-settings/` | Remaining phases: [docs/in-game-translation-plan.md](docs/in-game-translation-plan.md) |
| **One-file Windows exe** that installs itself and updates from this fork's releases | `port/windows/onefile/MeleeUnlocked.nsi`, `tools/package_windows_exe.sh`, `port/app/launcher_fork_update.h`, `tests/windows_exe/` | Offered to upstream with the update check pointed at upstream's releases |
| **Release and sync automation** | `.github/workflows/fork-*.yml`, `sync-upstream.yml`, `announce-on-ssbm-win.yml`, `.github/release-check/`, additions to `stagebuilder.yml` and `source-checks.yml` | See below |

`stagebuilder_fork/` is `sourceport/game/mexstages/stagebuilder_fork/`; `qt/` is `port/linux/launcher/qt/`.

`VERSION` stays upstream's version: the host checks the game library's host API version (`MU_HOST_API_VERSION` in
`port/runtime/abi/mu_host.h`), and YouGame matches builds by version.

## Keeping up with upstream

Two scheduled workflows do this. If `main` falls behind, look at their last run under Actions first: GitHub can stop
running a schedule, and "Run workflow" starts either one by hand.

- **Sync upstream Melee Unlocked** (`.github/workflows/sync-upstream.yml`, hourly) merges Hero88go/melee-unlocked's
  main onto main as the branch `sync/upstream` and opens one pull request. A clean merge gets Source checks and the
  full Stage Builder build, and the pull request merges itself when both pass. A merge that conflicts, or fails a
  check, waits in that pull request for a person; after fixing the branch, "Run workflow" checks it and merges it.
- **Fork auto release** (`.github/workflows/fork-auto-release.yml`, hourly and after each sync) builds and publishes
  the fork's release `X.Y.Z` from main once upstream has published `vX.Y.Z` (with its Windows zip) and main holds it:
  "Fork release build", then the draft ("Fork release publish"), the Windows zip and exe ("Fork Windows package") and
  "Fork release make public" (repository variable `AUTO_RELEASE_KEEP_DRAFT` = `true` stops at the draft). A failed
  step opens an issue "Automatic release X.Y.Z stopped".
- Pushes and merges that change upstream's `.github/workflows` need the `SYNC_TOKEN` secret (fine-grained token for
  this repository: Contents, Pull requests and Workflows, read and write); without it those syncs wait for a person.

When a sync conflicts, keep upstream's change and re-apply the fork's on top. Then follow the checks at the end of
[docs/stage-builder.md](docs/stage-builder.md).

## License

GPL-3.0-or-later, like upstream (see `LICENSE` and `NOTICE`). The Stage Builder module is GPL-3.0
(`sourceport/game/mexstages/stagebuilder/LICENSE`). The Stage Builder's browser editor and baker are a separate
program under their own license in the melee-stagebuilder repository; they are not part of this fork.

This fork is not affiliated with or endorsed by the Melee Unlocked project, YouGame, the Slippi team, Nintendo or
HAL Laboratory.
