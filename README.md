# Melee Unlocked: Stage Builder Edition

A mod and extension of [Melee Unlocked](https://github.com/hero88go/melee-unlocked#readme) that adds a
**stage builder** to the game and lets you **play your custom stages**, in local VS and online.

- **Build stages in the game.** VS Mode gets a **Stage Builder** row: pick your fighters and you are dropped
  into a match with the in-game editor open. Draw platforms, walls, polygons and circles, make them move, spin,
  crumble or break, and playtest them right away. When you're happy with a stage, export it as a shareable
  `.sbstage` file.
- **Custom stage matches in local VS.** The stage select gets a **Custom stage** tile next to the stage icons.
  Pick any stage you made or imported and play it with your normal VS rules (time, stocks, items).
- **Custom stage matches online.** The same tile is on the online stage select in **Slippi Direct**. If your
  opponent doesn't have your stage yet, their game downloads it from yours during the match check (only the
  stage data, size-checked and verified before it's saved), and you both play on it.
- **Share stages.** Exported and downloaded stages are plain files you can trade with friends or post anywhere.

> **Online today:** custom stages work in **1v1 Slippi Direct** matches. Doubles, Friends lobbies,
> Unranked and Ranked still play the normal stages.

Everything else is Melee Unlocked, unchanged. The fork is kept small so it follows each new Melee Unlocked
release. Nothing from the game is included: you supply your own Melee NTSC 1.02 ISO.

The stage builder itself (the browser editor, the baker and the native editor module) is developed in
[GHCANX/melee-stagebuilder](https://github.com/GHCANX/melee-stagebuilder).

## Install

1. Install [Melee Unlocked](https://github.com/hero88go/melee-unlocked#install) and check it runs with your ISO.
2. From this repository's [releases](https://github.com/GHCANX/melee-unlocked-stagebuilder/releases),
   download the zip for your system from the newest release whose name matches your Melee Unlocked version
   (for example `melee-unlocked-stagebuilder-v0.7.9-mu1.0.66-win64.zip` for Melee Unlocked 1.0.66 on Windows;
   `-compat` is for processors without AVX2).
3. Copy everything in the zip into your Melee Unlocked folder, replacing the files it asks about (keep a copy
   of the originals if you want to go back).
4. Start the game and open **VS Mode > Stage Builder**.

Your stages live in `Mods/StageBuilder/`: `exports/` (stages you made), `imports/` (stages from others) and
`downloads/` (stages you got online).

For how the fork works, what it changes, and how it keeps up with Melee Unlocked, see [FORK.md](FORK.md).

## Melee Unlocked

For everything about the game itself (features, settings, Slippi and YouGame online, controllers, building
from source, FAQ), read **[Melee Unlocked's README](https://github.com/hero88go/melee-unlocked#readme)**.
Questions about Melee Unlocked itself go to its repository and Discord; questions about the stage builder go
to this repository's issues.

## Credits

- **Bob ([GHCANX](https://github.com/GHCANX))**: creator of the Stage Builder and this fork.
- **Hero88go** ([hero88go/melee-unlocked](https://github.com/hero88go/melee-unlocked)): developer of Melee
  Unlocked, which this project is built on. See its README for the many people Melee Unlocked itself credits.
- **Bill** and **Emily**: testing help.

### Software used

- **[Claude](https://claude.ai) / [Claude Code](https://claude.com/claude-code)** (Anthropic): coding help
  across the stage builder and this fork.
- **[Melee Unlocked](https://github.com/hero88go/melee-unlocked)**, and through it the
  **[Melee decompilation](https://github.com/doldecomp/melee)** (doldecomp) and
  **[Slippi](https://github.com/project-slippi)**'s netplay, whose quick chat carries the online stage check.
- **[HSDRaw / HSDLib](https://github.com/Ploaj/HSDLib)** by Ploaj (MIT): reads and writes Melee's stage files.
- **[Python](https://www.python.org)** and **[Pillow](https://python-pillow.org)**: the browser editor's server,
  the baker and the export tools.
- **[.NET](https://dotnet.microsoft.com)** (C#): `hsdtool`, which builds the stage files.
- **[GCC](https://gcc.gnu.org)**, **[MSYS2](https://www.msys2.org) / MinGW-w64**, **MSVC**,
  **[CMake](https://cmake.org)** and **[Ninja](https://ninja-build.org)**: building the game library and the
  host for Linux and Windows.
- **[GitHub Actions](https://github.com/features/actions)**: builds, tests and releases.

## License

GPL-3.0-or-later, as Melee Unlocked. See `LICENSE` and `NOTICE`, which list every third-party component and its
license. The stage builder tools in GHCANX/melee-stagebuilder have their own license (see that repository).

This project is not affiliated with, endorsed by, or supported by Nintendo, HAL Laboratory or the Slippi team.
Super Smash Bros. Melee is the property of Nintendo and HAL Laboratory; this project contains none of its data.
