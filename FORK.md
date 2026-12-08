# Melee Unlocked with the Stage Builder built in

This repository is a fork of [hero88go/melee-unlocked](https://github.com/hero88go/melee-unlocked) (GPL-3.0-or-later).
It adds the native in-game editor of [GHCANX/melee-stagebuilder](https://github.com/GHCANX/melee-stagebuilder)
to the game library (`melee_game`), so players do not need a separately built library that matches their Melee
Unlocked version. Everything else is upstream Melee Unlocked, unchanged.

Nothing from the game is included. You supply your own Melee NTSC 1.02 ISO.

## What the fork changes

The diff against upstream is kept small so it rebases cleanly on each Melee Unlocked release and can be offered
upstream as it is:

| Change | Files |
|---|---|
| The Stage Builder module, registered as a `MuGrStage` by the `MU_MEX_STAGES` glob | `sourceport/game/mexstages/stagebuilder/` (GPL-3.0) |
| Battlefield's and Final Destination's init call `sb_attach_runtime` (`#ifdef MU_NATIVE`) | `sourceport/patches/stagebuilder-native.patch`, applied by `tools/prepare_native_sources.py` after `meleevs-native.patch` |
| `--match` starts the match from the main menu by itself, with 99 stocks, no time limit, pause allowed and each fighter in its own port (release builds refuse `--boot-match`) | `sourceport/game/shim/mu_boot_match.c`, `mu_vi.c` |
| CI that builds the game library for Linux and Windows and checks the editor is in it (upstream's `source-checks.yml` still runs its own checks) | `.github/workflows/stagebuilder.yml` |
| A workflow that brings in each new upstream release | `.github/workflows/sync-upstream.yml` |

`VERSION` stays upstream's version: the host checks the game library's host API version (`MU_HOST_API_VERSION`
in `port/runtime/abi/mu_host.h`), and YouGame matches builds by version.

## Using it

The fork's game library is a drop-in for the one in the matching Melee Unlocked release: same version, same
host API, built with the same switches as upstream's release (`--squad-strike --doubles`). Until the fork has
its own release packages, take the `melee_game` artifact of the CI run for your Melee Unlocked version and
either replace `melee_game.so` / `melee_game.dll` in the install, or point the Stage Builder at it with
`--game-dll`.

## Keeping up with upstream

`sync-upstream.yml` checks hero88go/melee-unlocked's newest `vX.Y.Z` tag every hour. For a new one it merges the
tag into a `sync/vX.Y.Z` branch, refreshes `sourceport/game/mexstages/stagebuilder/` from melee-stagebuilder's
main, and opens a pull request, where `stagebuilder.yml` builds and checks it. A merge conflict opens an issue
instead.

By hand:

```sh
git remote add upstream https://github.com/hero88go/melee-unlocked
git fetch upstream tag vX.Y.Z
git merge vX.Y.Z
```

If `stagebuilder-native.patch` no longer applies after a decomp update, regenerate it: prepare the sources with
upstream's two patches, make the two `sb_attach_runtime` edits, and save `git -C sourceport/extern/melee diff`
over against the prepared tree.

## License

GPL-3.0-or-later, like upstream (see `LICENSE` and `NOTICE`). The Stage Builder module is GPL-3.0
(`sourceport/game/mexstages/stagebuilder/LICENSE`). The Stage Builder's browser editor and baker are a separate
program under their own license in the melee-stagebuilder repository; they are not part of this fork.

This fork is not affiliated with or endorsed by the Melee Unlocked project, YouGame, the Slippi team, Nintendo or
HAL Laboratory.
