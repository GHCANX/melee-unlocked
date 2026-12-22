# Working in this repository

GHCANX/melee-unlocked is a fork of Hero88go/melee-unlocked: a native PC port of Melee, its launchers, and this fork's
additions. **Read [FORK.md](FORK.md) first**: it lists every feature the fork adds, with its files.

## Where things are

| Path | What it is |
|---|---|
| `port/app/` | Windows launcher (`launcher.cpp` and the `launcher_*.inl` pages it includes) and logic shared with Linux |
| `port/linux/launcher/` | Linux launcher: `core/` (no UI), `qt/` (the shipped one), `imgui/` (fallback) |
| `port/runtime/` | The game's host: `gx/` rendering, overlays and F1 settings, `hle/` system calls and Slippi, `host/` |
| `sourceport/game/` | Native game code. `shim/` bridges to the host, `mexstages/` holds the stages and the Stage Builder |
| `sourceport/patches/` | Our edits to the Melee decomp, applied to the submodule `sourceport/extern/melee` |
| `lang/`, `lang/pc-settings/` | Launcher text and in-game text, one file per language |
| `stages/`, `stages-catalog.json` | Default custom stages and the list the launchers show |
| `port/tests/`, `tools/` | Tests; build, packaging and check scripts |
| `.github/workflows/` | `fork-*` and `sync-upstream` are the fork's; `source-checks` and `stagebuilder` run on pull requests |

## Rules

- **Keep the diff against upstream small.** Put new code in new files, with short hooks in upstream's files. Don't
  reformat or reorganise upstream's files: upstream is merged into `main` often.
- **Never edit `sourceport/extern/melee` directly** as a way to change the game. Change the patch in
  `sourceport/patches/` (how to regenerate it: [docs/stage-builder.md](docs/stage-builder.md)).
- **Don't change `VERSION`.** It is upstream's, and online matches pair builds by it.
- **Launcher features go in both launchers**, Windows and Linux Qt. New launcher text needs a line in all eight
  `lang/*.txt` files.
- **Online play and replays must stay in sync.** Say in the pull request when a change touches the simulation.
- `sourceport/game/mexstages/stagebuilder/` is a copy of GHCANX/melee-stagebuilder's `native/stagebuilder/`. Change it
  there, then copy it here and update `UPSTREAM`.
- Adding, upstreaming or dropping a fork feature updates the table in `FORK.md` in the same pull request.
- No game data in the repository. Tests that need the real game need the owner's ISO, so say plainly what was not
  tried in the game.

## Build and test

Fast checks, no build:

```sh
python3 tools/check_stages_catalog.py
python3 -m unittest discover -s tools -p release_integration_test.py
```

The Linux launcher and its core test (Ubuntu 24.04, about two minutes, no game or ISO needed). Packages: the list under
"Install the host's libraries" in `.github/workflows/stagebuilder.yml`, plus `gcc-14 g++-14 ninja-build`.

```sh
python3 tools/gen_port_headers.py /tmp/port-gen
cmake -S . -B build-host -G Ninja -DCMAKE_C_COMPILER=gcc-14 -DCMAKE_CXX_COMPILER=g++-14 -DCMAKE_BUILD_TYPE=Release \
  -DMELEE_BUILD_NATIVE_LINUX=ON -DMELEE_LINUX_GRAPHICS=ON -DMELEE_DOUBLES=ON -DMELEE_SQUAD_STRIKE=ON \
  -DYOUGAME_RANKED_BRANCH=ON -DMELEE_LINUX_GAME_LIBRARY="$PWD/build-game/melee_game.so" -DMELEE_PORT_GEN=/tmp/port-gen
cmake --build build-host --target melee_launcher linux_launcher_core_test --parallel
build-host/port/linux/full/launcher/linux_launcher_core_test
```

Everything for Linux, packaged: `bash tools/build_linux_release.sh`. The Windows launcher and host only build with MSVC,
so CI is the check for them. Documentation-only pull requests skip the game builds.

## Releases

Workflows sync upstream and publish fork releases ([FORK.md](FORK.md) says how, and what to do when they stall). Release notes are `release-notes/fork-*.md`.

## More detail

- [docs/stage-builder.md](docs/stage-builder.md): the Stage Builder in game, online and in replays
- [docs/in-game-translation-plan.md](docs/in-game-translation-plan.md): translating in-game text, done and left
- [docs/lunar-replay-upload.md](docs/lunar-replay-upload.md): Lunar Melee uploads
- [docs/build-source-port.md](docs/build-source-port.md), [docs/linux-native-0.9.md](docs/linux-native-0.9.md): full builds
- [docs/mu-net-protocol.md](docs/mu-net-protocol.md): online protocol
