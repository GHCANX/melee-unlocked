An unofficial build of Melee Unlocked from [GHCANX/melee-unlocked](https://github.com/GHCANX/melee-unlocked)'s `main`: upstream's version **1.0.78** with this fork's changes on top.

> **Not tested in the real game.** Every change below passed its automated checks and the builds passed CI, but nobody has played this build or tried these features in the game yet. Keep a copy of your current install if you rely on it.

**The game itself reports version 1.0.78**, as 1.0.81 did, so online play still matches players on 1.0.78 and on fork 1.0.81. Only this release's name is 1.0.82.

## New in this build
- **Custom stages page** in both launchers (#25). The Mods page has a **Custom stages** button: it lists the curated Stage Builder stages from this repository, with **Get** (downloads the stage, checks its size and SHA-256 and installs it in `Mods/StageBuilder/imports`, where the game's Custom stage tile lists it), **Update** and **Remove**.
- **Three custom stages ship with the game** (#24, #25): **Pendulum Pit** and **Twin Pendulum** (pendulum balls over Battlefield; hit them to swing them) and **Crumble Tiles**. They are installed already in every download. The Stage Builder module also gained optional wear for crumble shapes; stages without it play as before.
- **Game language follows a Japanese launcher** (#23). The PC settings' Game language has a new first choice, **Automatic**: when the launcher is in Japanese the game gets Japanese menus, names and announcer; any other launcher language keeps the game's own choice. Japanese and English still force either. Existing settings files keep working (Automatic replaces "The game's own choice").

Still here from 1.0.81: upstream 1.0.78's rooms, lobby and Leaderboard, custom stage matches replaying on their custom stage, the Linux launcher's chat scrollback, emoji picker, wide layout and Leaderboard page, Windows as one exe with uninstall and fork updates, full-size MP4 export of replays, PC settings (F1) translated, the Linux AppImage and the Stage Builder.

## Downloads
- **Linux:** `MeleeUnlocked-1.0.82-linux-x86_64.tar.gz` (unpack, then run `MeleeUnlocked` in its folder) or `MeleeUnlocked-1.0.82-x86_64.AppImage`. Qt and every library are bundled. For the GameCube adapter, see `51-melee-unlocked-gc-adapter.rules` in the folder, or run the AppImage with `--install-udev-rules`.
- **Windows, one file:** `MeleeUnlocked-1.0.82-win64.exe`. Run it: the first time it unpacks into `%LOCALAPPDATA%\MeleeUnlocked\Game`, adds a **Melee Unlocked** shortcut to the Start menu and starts the launcher; later runs start the launcher straight away. An install from an earlier fork exe is offered this one by its launcher, or run this exe over it. Your settings, saves, replays and mods there are never overwritten. Uninstall from **Settings > Apps**. Not code-signed: SmartScreen may say "Windows protected your PC" (choose **More info**, then **Run anyway**).
- **Windows zip:** `MeleeUnlocked-1.0.82-win64.zip`, the same files: unpack it into a new folder and run `MeleeUnlockedLauncher.exe`. It is upstream's official 1.0.78 Windows package with this fork's builds put in: the Source Port (`melee_source.exe`, `melee_game.dll`), its build for processors without AVX2 (included, not downloaded), the launcher, the F1 translations (`lang/`) and the Stage Builder (`StageBuilder/`). Everything else, including the older Static Recomp engine (`melee_port.exe`) and the DLSS, XeSS and shader files, is upstream's 1.0.78 as shipped. Not code-signed.

You need your own Melee NTSC 1.02 disc image. None is included.

## Good to know
- **Tested:** automated checks only. CI built the game library, host and launcher for Linux and Windows (AVX2 and SSE2), the Stage Builder kit, and the Linux tar.gz and AppImage. Before publishing, each package (the tar.gz, the AppImage, the Windows zip) was checked to carry every feature: the Stage Builder kit, the catalog stages installed, every translation file, the fork's own programs (Windows: byte for byte as CI built them), and the Custom stages page, custom-stage replays, Automatic game language and MP4 export compiled in. The exe is checked on a Windows runner (install, update, move, uninstall, in-use, and every file of the zip unpacked byte for byte). The launcher's own fork update has not been run on Windows. Not play-tested.
- **Source:** tag `1.0.82` is `main` at c88184d, which CI built as it is. Linux was built on Ubuntu 24.04 with GCC 14; the Lab view's fighter packs are upstream's `content-1` download, as in the official build.
- **License:** GPL-3.0-or-later. The overlay files in `StageBuilder/` are data under PolyForm Noncommercial 1.0.0 (`StageBuilder/LICENSE.md`).
