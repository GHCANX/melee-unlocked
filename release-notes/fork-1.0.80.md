An unofficial build of Melee Unlocked from [GHCANX/melee-unlocked](https://github.com/GHCANX/melee-unlocked)'s `main`: upstream **1.0.77** with this fork's changes merged on top.

> **Not tested in the real game.** Every feature below passed its automated checks and the builds passed CI, but nobody has played this build or tried these features in the game yet. Keep a copy of your current install if you rely on it.

**The game itself reports version 1.0.77**, so online play (Slippi, YouGame) matches players on the official 1.0.77. Only this release's name is 1.0.80. Players still on 1.0.76 or on fork 1.0.79 (which reports 1.0.76) are no longer matched with this build.

## New in this build
The fork now sits on upstream's **1.0.77** (#16). From upstream:
- **Wii Setup** (Windows). A **Wii Setup** button beside **Browse** downloads the Melee Unlocked for Wii companion (`MU-Wii-Setup-1.2.44.exe`, into `%LOCALAPPDATA%\MeleeUnlocked\Wii`), checks its SHA-256 and opens it with the disc image you selected. The Wii version keeps its own folder, separate from this one. See upstream's Wii guide (`docs/wii.md`).
- **Skip Wii players in Ranked and Unranked.** A matchmade game against a Melee for the Wii opponent is left and the search goes on. Direct and Friends rooms are unaffected.
- **Plugins API 2.** A plugin can live in its own folder, `Mods/Plugins/<name>/<name>.dll`, beside SHFFL, and gets the scene, Slippi Direct, a button mask, drawing, and each online game's report and replay. Plugins appear as rows in the Online menu, and work on Linux too. Withheld buttons apply only outside a match.
- **Triples on two adapters.** A second GameCube adapter's sockets feed players 5 and 6.
- **PhobGCC for Xbox-mode pads.** A box with a PhobGCC stick (a HayBox in Xbox mode) gets the calibration, filters, scope and menu on its Xbox controller tab.
- **Silhouettes and Lighter looks:** a stage piece drawn once in a match stays drawn, so pieces no longer flash or pop in as the camera moves.
- **Linux:** under gamescope (SteamOS game mode) pads no longer read as neutral, and `.zip` mods unpack (the release ships `7za`).

Fixes for the fork's own features on 1.0.77:
- **Linux:** the game library fit its memory window again. The Stage Builder's import buffer moved off static memory (#17).
- **Windows:** the launcher built again. Export video and Wii Setup had used the same window message; Export video's moved (#19).
- Faster CI for pull requests and builds (#18). Nothing in the game changes.

Still here from 1.0.78 and 1.0.79: Windows as one exe with uninstall and fork updates (#14), full-size MP4 export of replays (#10, #11, #5), PC settings (F1) fully translated (#12, #7), the Linux AppImage (#6) and the Stage Builder (#9).

## Downloads
- **Windows, one file:** `MeleeUnlocked-1.0.80-win64.exe`. Run it: the first time it unpacks into `%LOCALAPPDATA%\MeleeUnlocked\Game`, adds a **Melee Unlocked** shortcut to the Start menu and starts the launcher; later runs start the launcher straight away. An install from 1.0.79's exe is offered this one by its launcher, or run this exe over it. Your settings, saves, replays and mods there are never overwritten. Uninstall from **Settings > Apps**. Not code-signed: SmartScreen may say "Windows protected your PC" (choose **More info**, then **Run anyway**).
- **Windows zip:** `MeleeUnlocked-1.0.80-win64.zip`, the same files: unpack it into a new folder and run `MeleeUnlockedLauncher.exe`. It is upstream's official 1.0.77 Windows package with this fork's builds put in: the Source Port (`melee_source.exe`, `melee_game.dll`), its build for processors without AVX2 (included, not downloaded), the launcher, the F1 translations (`lang/`) and the Stage Builder (`StageBuilder/`). Everything else, including the older Static Recomp engine (`melee_port.exe`) and the DLSS, XeSS and shader files, is upstream's 1.0.77 as shipped. Not code-signed.
- **Linux:** `MeleeUnlocked-1.0.80-linux-x86_64.tar.gz` (unpack, then run `MeleeUnlocked-1.0.77/MeleeUnlocked`) or `MeleeUnlocked-1.0.80-x86_64.AppImage`. Qt and every library are bundled. For the GameCube adapter, see `51-melee-unlocked-gc-adapter.rules` in the folder, or run the AppImage with `--install-udev-rules`.

You need your own Melee NTSC 1.02 disc image. None is included.

## Good to know
- **Updates:** the Windows exe's install updates from this fork's releases. The zip, the tar.gz and the AppImage's folder update from the official releases: when upstream publishes a newer version, the launcher offers it, and installing it replaces this build and its features unless upstream has them.
- **Tested:** automated checks only. CI built the game library, host and launcher for Linux and Windows (AVX2 and SSE2), checked the Stage Builder is in each, fuzzed the Stage Builder's stage transfer, ran upstream's source checks, and built the Linux tar.gz and AppImage. The exe is checked on a Windows runner (install, update, move, uninstall, in-use, and every file of the zip unpacked byte for byte). Wii Setup and the launcher's own fork update have not been run on Windows. Not play-tested.
- **Source:** tag `1.0.80` is `main` at 8a70501, which CI built as it is. Linux was built on Ubuntu 24.04 with GCC 14; the Lab view's fighter packs are upstream's `content-1` download, as in the official build.
- **License:** GPL-3.0-or-later. The overlay files in `StageBuilder/` are data under PolyForm Noncommercial 1.0.0 (`StageBuilder/LICENSE.md`).
