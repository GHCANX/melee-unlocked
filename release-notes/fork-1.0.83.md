An unofficial build of Melee Unlocked from [GHCANX/melee-unlocked](https://github.com/GHCANX/melee-unlocked)'s `main`: upstream's version **1.0.79** with this fork's changes on top.

> **Not tested in the real game.** Every change below passed its automated checks and the builds passed CI, but nobody has played this build or tried these features in the game yet. Keep a copy of your current install if you rely on it.

**The game itself reports version 1.0.79**, so online play matches players on the official 1.0.79. Only this release's name is 1.0.83. Players on 1.0.78 or on fork 1.0.81 (which reports 1.0.78) are no longer matched with this build.

## New since 1.0.81
From this fork:
- **Custom stages page** in both launchers (#25): the Mods page's **Custom stages** button lists the curated Stage Builder stages from this repository, with **Get** (downloads the stage, checks its size and SHA-256 and installs it in `Mods/StageBuilder/imports`, where the game's Custom stage tile lists it), **Update** and **Remove**.
- **Six custom stages ship with the game**, installed already in every download (#24, #27, #28, #29): **Pendulum Pit**, **Twin Pendulum**, **Crumble Tiles**, **Barrel Roll** (a hollow square that turns every 25 seconds), **Seesaw** (a plank that tips under weight and attacks) and **Rope Bridge** (ten planks that sag, bounce, snap under a crowd and reel back). The Stage Builder module gained the shapes they use; older stages play as before.
- **In-game text in your language** (#23, #26): the PC settings' Game language has a new first choice, **Automatic**, which gives the Japanese game when the launcher is in Japanese (also when the game runs from a Versions folder). The Esc menu, the Practice menu and its banners, chat and the lobby panel now follow the launcher's language in all eight languages, drawn in Melee's own font, accents included.

From upstream 1.0.79:
- A replay with a fighter this game has no data for leaves that port empty instead of crashing.
- Two "Memory Empty" crashes fixed: name tags in long matches, and the Stage Builder's in-match menu text.
- A player on Melee for the Wii shows **Wii** after their name under the percent.
- Looping sounds stop when a match found mid-warm-up leaves Training or VS.
- `melee_game.dll` held by another program at start is retried for up to five seconds.
- Linux: a Steam Controller's own pad is read when Steam gives no virtual controller.
- Launcher chat paints about four times faster; a chat name's player card opens above the name when it would cover the box.

Still here: custom stage matches replaying on their custom stage, the Linux launcher's chat scrollback, emoji picker, wide layout and Leaderboard page, Windows as one exe with uninstall and fork updates, full-size MP4 export of replays, PC settings (F1) translated, the Linux AppImage and the Stage Builder.

## Downloads
- **Linux:** `MeleeUnlocked-1.0.83-linux-x86_64.tar.gz` (unpack, then run `MeleeUnlocked` in its folder) or `MeleeUnlocked-1.0.83-x86_64.AppImage`. Qt and every library are bundled. For the GameCube adapter, see `51-melee-unlocked-gc-adapter.rules` in the folder, or run the AppImage with `--install-udev-rules`.
- **Windows, one file:** `MeleeUnlocked-1.0.83-win64.exe`. Run it: the first time it unpacks into `%LOCALAPPDATA%\MeleeUnlocked\Game`, adds a **Melee Unlocked** shortcut to the Start menu and starts the launcher; later runs start the launcher straight away. An install from an earlier fork exe is offered this one by its launcher, or run this exe over it. Your settings, saves, replays and mods there are never overwritten. Uninstall from **Settings > Apps**. Not code-signed: SmartScreen may say "Windows protected your PC" (choose **More info**, then **Run anyway**).
- **Windows zip:** `MeleeUnlocked-1.0.83-win64.zip`, the same files: unpack it into a new folder and run `MeleeUnlockedLauncher.exe`. It is upstream's official 1.0.79 Windows package with this fork's builds put in: the Source Port (`melee_source.exe`, `melee_game.dll`), its build for processors without AVX2 (included, not downloaded), the launcher, the F1 translations (`lang/`) and the Stage Builder (`StageBuilder/`). Everything else, including the older Static Recomp engine (`melee_port.exe`) and the DLSS, XeSS and shader files, is upstream's 1.0.79 as shipped. Not code-signed.

You need your own Melee NTSC 1.02 disc image. None is included.

## Good to know
- **Tested:** automated checks only. CI built the game library, host and launcher for Linux and Windows (AVX2 and SSE2), the Stage Builder kit, and the Linux tar.gz and AppImage. Before publishing, each package (the tar.gz, the AppImage, the Windows zip) was checked to carry every feature: the Stage Builder kit, the catalog stages installed, every translation file, the fork's own programs (Windows: byte for byte as CI built them), and the Custom stages page, custom-stage replays, Automatic game language and MP4 export compiled in. The exe is checked on a Windows runner (install, update, move, uninstall, in-use, and every file of the zip unpacked byte for byte). The launcher's own fork update has not been run on Windows. Not play-tested.
- **Source:** tag `1.0.83` is `main` at 0570687, which CI built as it is. Linux was built on Ubuntu 24.04 with GCC 14; the Lab view's fighter packs are upstream's `content-1` download, as in the official build.
- **License:** GPL-3.0-or-later. The overlay files in `StageBuilder/` are data under PolyForm Noncommercial 1.0.0 (`StageBuilder/LICENSE.md`).
