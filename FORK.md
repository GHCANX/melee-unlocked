# Melee Unlocked with the Stage Builder built in

This repository is a fork of [hero88go/melee-unlocked](https://github.com/hero88go/melee-unlocked) (GPL-3.0-or-later).
It adds the native in-game editor of [GHCANX/melee-stagebuilder](https://github.com/GHCANX/melee-stagebuilder)
to the game library (`melee_game`), so players do not need a separately built library that matches their Melee
Unlocked version. Everything else is upstream Melee Unlocked, unchanged.

The `1.0.71-linuxlauncher` and `1.0.75-linuxlauncher` branches are also merged with [GHCANX/melee-unlocked](https://github.com/GHCANX/melee-unlocked)'s
`main` (upstream 1.0.71, then 1.0.75, plus its Qt Linux launcher and Linux build fixes). Those files are that fork's, not this one's:
only the Stage Builder lines in them are listed below.

Nothing from the game is included. You supply your own Melee NTSC 1.02 ISO.

## What the fork changes

The diff against upstream is kept small so it rebases cleanly on each Melee Unlocked release and can be offered
upstream as it is:

| Change | Files |
|---|---|
| The Stage Builder module, registered as a `MuGrStage` by the `MU_MEX_STAGES` glob | `sourceport/game/mexstages/stagebuilder/` (GPL-3.0, copied from melee-stagebuilder's `native/stagebuilder/`) |
| Decomp hooks (`#ifdef MU_NATIVE`): Battlefield's and Final Destination's init call `sb_attach_runtime`; VS Mode gets a **Stage Builder** row (the seven rows are squeezed to fit, `sb_menu_vs_layout`); a Stage Builder session is a time match with no clock (one player can start it, nobody runs out), pause allowed; `mu_stage_data` lets a stage slot hold a Stage Builder stage, and the ground param lookups (item rates, music) use its host's rows (`sb_slot_param_stkind`) | `sourceport/patches/stagebuilder-native.patch`, applied by `tools/prepare_native_sources.py` after `meleevs-native.patch` |
| The VS Mode row's label, description and session; stage slot detection | `sourceport/game/mexstages/stagebuilder_fork/` (`sb_menu.c`, `sb_menu_label_art.h` from `tools/bake_stagebuilder_label.py`, `sb_slots.c`) |
| A Stage Builder session skips stage select (`mu_test_vs_stage` returns the session's stage) | `sourceport/game/shim/mu_lab.c`, `sourceport/game/include/mu_native.h` |
| `--match` starts the match from the main menu by itself, with 99 stocks, no time limit, pause allowed and each fighter in its own port (release builds refuse `--boot-match`) | `sourceport/game/shim/mu_boot_match.c`, `mu_vi.c` |
| CI that builds the game library for Linux and Windows (AVX2 and SSE2 each) and checks the editor is in it; the host programs are rebuilt only when their own sources change, the game library goes through ccache, and the stage-transfer fuzzing runs as its own job (upstream's `source-checks.yml` still runs its own checks) | `.github/workflows/stagebuilder.yml` |
| The editor's base stage: the release's overlay joined onto the player's own retail stage file by the game itself (no helper program), served from memory during sessions only | `sourceport/game/mexstages/stagebuilder_fork/sb_base.c`, `sb_base_merge.c`, `sourceport/game/shim/mu_dvd.c` (`sb_dvd_override`), `mu_lab.c` |
| The launcher's **Opponent stages** switch (`launcher.ini` `sbdownloads=1`, passed to the game as `MELEE_SB_DOWNLOADS`, or `--sb-downloads`; off, or an inherited value with the switch off, means no download and the plain stage). Windows: beside the Beta lobby's on the Classic look, right under it on the sidebar look (`MeleeUnlockedLauncher.exe`). Linux: the Qt launcher's sidebar button right under **Try the Beta lobby** (a checkbox under the Beta's in the ImGui fallback), also set for `--play`; shipped as `MeleeUnlocked` with its Qt libraries and plugins (`lib/`, `qt.conf`, `tools/stagebuilder_qt_runtime.py`) for installs whose launcher had no Qt | `port/app/launcher.cpp`, `launcher_skin.cpp`, `launcher_skin.h`, `main.cpp`, `port/runtime/host/send_logs.cpp`, `port/linux/launcher/core/launcher_core.cpp`, `launcher_core.h`, `port/linux/launcher/qt/Sidebar.cpp`, `SkinPaint.h`, `MainWindow.cpp`, `port/linux/launcher/imgui/launcher_imgui.cpp`, `port/tests/linux_launcher_core_test.cpp`, `tools/stagebuilder_qt_runtime.py` |
| CI runs only on pushes to the `staging` branch (work is merged into `staging`, then `staging` into `main` by pull request); upstream's checks are kept but triggered the same way | `.github/workflows/stagebuilder.yml`, `source-checks.yml` (`on:` only) |
| Matchmade Doubles: the home owner's custom stage pick on the Doubles panel (D-Pad Left/Right while the home is idle), and the agreement before the splash that can replace the stage the room drew | `sourceport/game/include/mu_friends4_css.inc` (`mu_f4_panel`), `sourceport/game/shim/mu_slippi_menu.c` (`mu_slippi_splash_init`) |
| Automatic updates to each new upstream release, and release packages (the Linux zips carry the Qt launcher's `lib/` and `qt.conf`; CI installs Qt 6 and runs the launcher's core test) | `.github/workflows/sync-upstream.yml`, `release-stagebuilder.yml`, `stagebuilder.yml`, `tools/stagebuilder_publish.sh` |

`VERSION` stays upstream's version: the host checks the game library's host API version (`MU_HOST_API_VERSION`
in `port/runtime/abi/mu_host.h`), and YouGame matches builds by version.

## Using it

The fork's game library is a drop-in for the one in the matching Melee Unlocked release: same version, same
host API, built with the same switches as upstream's release (`--squad-strike --doubles`). Download the zip for
your system from the `stagebuilder-vX.Y.Z` release that matches your Melee Unlocked version (`-compat` = for
processors without AVX2) and copy everything in it into the install folder: `melee_game.so` / `melee_game.dll`
replaces the install's (keep the originals), and the `StageBuilder/` folder (the base stage overlays, data only, and
`VERSION`, built by `stagebuilder.yml`'s `kit` job from the melee-stagebuilder commit in
`sourceport/game/mexstages/stagebuilder/UPSTREAM`) goes beside the game.

In the game:

- **VS Mode > Stage Builder**: pick fighters, and the match starts straight away on the Stage Builder stage with
  the in-game editor open (no stage select, a time match with no clock; one player is enough). The stage is the host the editor saved
  (Battlefield or Final Destination: change it with the stage menu's Host row, then restart the session), or a stage
  installed in another slot when `Mods/StageBuilder/session_stage.txt` names one (`mu_export.py --install --slot`).
  Battlefield if neither. The baked stage's shapes can be edited there.
  Leaving to the menus ends the session.
- **Custom stage** (VS stage select, a stage icon of its own left of the random icon, inside the stage grid so 4:3 shows it too): A opens a list of your exported and imported `.sbstage` files;
  D-Pad Up/Down picks, A plays it on its host with your VS rules (time, stocks, items), B closes. The editor is shut
  during the match and your own editor stage is left alone. The camera limits and blast zone are the stage's own.
  (`mexstages/stagebuilder_fork/sb_play.c`, hooks in `mnstagesel.c` via `stagebuilder-native.patch`).
- **Custom stage online** (Slippi Direct, 1v1): the same tile on the online stage select. The match is played on the
  custom stage only if both players have the very same `.sbstage` (exports, imports or `Mods/StageBuilder/downloads`)
  and the same Stage Builder release; otherwise both play the plain host stage, and the tile's hint on the next stage
  select says why (`they lack it`, `you lack theirs`, `no answer`). When the match scene starts on Battlefield or Final
  Destination, the games compare a 64-bit SHA-256 of the file over quick chat, as Melee Maker exchanges builds (quick
  chat must be on); a match there with nobody's custom stage starts up to 1.5 s later
  (`mexstages/stagebuilder_fork/sb_online.c`, called from `maker/platform/hooks.c`).
- **Custom stage in YouGame Friends rooms of 3 to 6** (Team Battle included): the room's host has the same tile on
  its stage select (a Friends room is Slippi Direct for the game; guests only watch the host's stage select). Quick
  chat cannot tell several senders apart, so the games agree over their hosts' Stage Builder channel instead
  (`sb_on_group`; `sb_stage_wire.h` kinds `kPropose`..`kPlain`, game operations `kOpPeers`..`kOpReset`, state
  `Agreement`): the host's game proposes the stage's key to every other game, each one looks for the stage (and
  downloads it, with Opponent stages on), answers HAVE or MISSING, and the proposer decides PLAY only when every
  other game has it. Each game plays the custom stage only on that PLAY, so a single player without the stage, or
  a game whose host lacks the channel (a stock host, or a Stage Builder release older than v0.7.14), means the plain
  host stage for everyone. The tile's hint then says `someone lacks it`. A match with nobody's custom stage on
  Battlefield or Final Destination starts up to 1.5 s later. A two-player room uses the quick chat check above.
- **Custom stage in matchmade YouGame Doubles**: the queue has no stage select (Rooms draws the stage), so the home's
  owner picks a stage on the Doubles panel's grey row with D-Pad Left/Right while the home is idle (`D-Pad: custom
  stage`, then `Stage: <name>`). When the match is set up, `mu_slippi_splash_init` calls `sb_online_splash` before
  the splash preloads the stage: the host's `kOpPeers` reply says it is a Doubles match (4th byte 2), and the same
  agreement as above runs among all four games. The owner whose game has the lowest port proposes, if both homes
  picked one; each answerer checks it can join the stage onto its own disc stage before saying HAVE. On PLAY every
  game swaps the drawn stage for the custom stage's Battlefield or Final Destination; otherwise the drawn stage
  stays and the panel row shows why (`someone lacks it`, `no answer`). A Doubles match with nobody's pick reaches
  its splash up to 1.5 s later; the replay and the match report still name the drawn stage.
- **Stage download online**: when both games' hosts carry the Stage Builder transfer (`NP_MSG_MU_SB_STAGE` 0xEF, caps5
  bit 0x80, game command 0xCD; `port/runtime/hle/sb_stage_wire.h`), a player who lacks the opponent's stage gets its
  `stage.json` (at most 32000 bytes, nothing else) from the opponent's host during the check. The game keeps it only if
  it hashes to the key both agreed on and parses as a stage, then writes `Mods/StageBuilder/downloads/<key>.sbstage`
  (a name it makes itself; the oldest of 24 goes to make room). Downloads show in the Custom stage list. A stock
  Melee Unlocked host answers "unknown command" to 0xCD and the game plays as above (both need the file already).
  Downloads happen only with **Opponent stages** on in the launcher (off by default; the tile then says "downloads
  off"). A host sends its stage to each peer once per offer, drops a peer's stage messages past 4 a second, and stops
  offering once the pre-match check ends, so an opponent cannot make it upload the stage over and over.
- **Any stage slot**: a Stage Builder stage baked into another stage's file (`mu_export.py --slot GrXx`, or
  *Stage slot* in the browser editor) is played in that stage's slot. The baker pads the file to the slot's count of
  map parts, which Melee Unlocked requires of a replacement stage file. Offline only: online play keeps the retail
  stages.
- **No commands, no baking.** When the stage select opens, the game makes the editor's base stages (Battlefield and
  Final Destination from your own disc with the editor's live pool) in memory, by joining the release's
  `StageBuilder/base_<host>.overlay.dat` onto them (a few milliseconds; no program runs). They are served from
  memory during Stage Builder sessions and agreed online custom stage matches only: normal and online matches keep the retail stage, and nothing goes into `Mods/Files`. If it cannot be made,
  `Mods/StageBuilder/base/status.txt` says why.
- **Stage menu**: press **Y** in the editor with nothing selected (it was Z + D-Pad Up, which Melee Unlocked's lobby chat
  also uses).
- **Export** in the stage menu writes `Mods/StageBuilder/exports/<name>.sbstage`, the shareable format. Set the name on
  the stage page's **Name** row: a named stage exports as `<name>.sbstage` (exporting again overwrites it); an unnamed
  one gets a dated file name.
- **Load stage** (the stage menu's third page) lists the `.sbstage` files in `Mods/StageBuilder/imports/` and your
  exports, and loads the one you pick into the editor. Offline only.

## Keeping up with upstream

`sync-upstream.yml` checks hero88go/melee-unlocked's newest `vX.Y.Z` tag every hour. For a new one it:

1. merges the tag into a `sync/vX.Y.Z` branch, refreshes `sourceport/game/mexstages/stagebuilder/` from
   melee-stagebuilder's main, and opens a pull request;
2. builds the game library for Linux and Windows (`stagebuilder.yml`);
3. if the merge conflicts or the build fails, lets Claude Code fix the branch and builds again (needs the
   `ANTHROPIC_API_KEY` or `CLAUDE_CODE_OAUTH_TOKEN` secret);
4. when a build passes, merges the pull request into main and publishes the **pre-release**
   `stagebuilder-vX.Y.Z`. Mark it final once it has been played in game;
5. otherwise opens an issue. Fix `sync/vX.Y.Z` by hand and run the workflow again with `version=vX.Y.Z`.

GitHub refuses pushes that change `.github/workflows` from the workflow's own token. Add a `SYNC_TOKEN` secret
(a personal access token with `workflow` scope) so releases that change upstream's workflows go through too.
`release-stagebuilder.yml` (run by hand) builds and publishes any branch or commit.

By hand:

```sh
git remote add upstream https://github.com/hero88go/melee-unlocked
git fetch upstream tag vX.Y.Z
git merge vX.Y.Z
```

If `stagebuilder-native.patch` no longer applies after a decomp update, regenerate it: in
`sourceport/extern/melee`, apply upstream's two patches and commit that as a base, apply the old Stage Builder
patch with `git apply -3` (or redo its edits by hand), then save `git -C sourceport/extern/melee diff` against the
base as the new patch.

## License

GPL-3.0-or-later, like upstream (see `LICENSE` and `NOTICE`). The Stage Builder module is GPL-3.0
(`sourceport/game/mexstages/stagebuilder/LICENSE`). The Stage Builder's browser editor and baker are a separate
program under their own license in the melee-stagebuilder repository; they are not part of this fork.

This fork is not affiliated with or endorsed by the Melee Unlocked project, YouGame, the Slippi team, Nintendo or
HAL Laboratory.
