An unofficial build of Melee Unlocked from [GHCANX/melee-unlocked](https://github.com/GHCANX/melee-unlocked)'s `main`: the fork synced with upstream's `main`, which now carries upstream's version **1.0.78**, plus this fork's changes on top.

> **Not tested in the real game.** Every change below passed its automated checks and the builds passed CI, but nobody has played this build or tried these features in the game yet. Keep a copy of your current install if you rely on it.

**The game itself reports version 1.0.78** (upstream's `VERSION`), so online play matches players on 1.0.78. Only this release's name is 1.0.81. Players on 1.0.77 or on fork 1.0.80 (which reports 1.0.77) are no longer matched with this build.

## New in this build
Synced with upstream's `main` (#20). From upstream:
- **Launcher rooms:** the host may **Start** alone (later joiners come straight into the game room); privacy and passwords are enforced, and a room that refuses for its password asks for it and joins again. A room that failed to open no longer shows **Leave room**.
- **Lobby:** the Beta lobby is on by default; chat reactions; clickable tags; your own stock icon; the new sidebar, with **Leaderboard** and **Friends** (Brawl Online's table, your row tinted and pinned under it).
- **VS Mode:** Wizzrobe, RapMonster and Jmook play as themselves instead of a level 1 CPU.
- **Looks:** Diet Classic and Diet 64 show their disc's own fighters.
- Upstream merged the fork's MP4 export, F1 translations, AppImage and Stage Builder itself; where both sides had a copy, upstream's is now used.

From this fork:
- **Replays of custom stage matches play on the custom stage** (#22). A match played on a custom stage records the stage's key and name in its replay, and the launcher's **Watch** and **Export video** play it on that stage when you have a copy in `Mods/StageBuilder`. Replay cards show `<name> (Battlefield)`. Older replays, and Stage Builder editor sessions, still play on the plain host stage.
- **Linux launcher** (#21): the Beta lobby's chat scrolls back through its history; an emoji and icon picker in the public chat and in direct messages; the pages widen with the window; and a **Leaderboard** page with YouGame's top 10.

Still here: Windows as one exe with uninstall and fork updates, full-size MP4 export of replays, PC settings (F1) translated, the Linux AppImage and the Stage Builder.

## Downloads
- **Linux:** `MeleeUnlocked-1.0.81-linux-x86_64.tar.gz` (unpack, then run `MeleeUnlocked` in its folder) or `MeleeUnlocked-1.0.81-x86_64.AppImage`. Qt and every library are bundled. For the GameCube adapter, see `51-melee-unlocked-gc-adapter.rules` in the folder, or run the AppImage with `--install-udev-rules`.
- **Windows, one file:** `MeleeUnlocked-1.0.81-win64.exe`. Run it: the first time it unpacks into `%LOCALAPPDATA%\MeleeUnlocked\Game`, adds a **Melee Unlocked** shortcut to the Start menu and starts the launcher; later runs start the launcher straight away. An install from 1.0.79's or 1.0.80's exe is offered this one by its launcher, or run this exe over it. Your settings, saves, replays and mods there are never overwritten. Uninstall from **Settings > Apps**. Not code-signed: SmartScreen may say "Windows protected your PC" (choose **More info**, then **Run anyway**).
- **Windows zip:** `MeleeUnlocked-1.0.81-win64.zip`, the same files: unpack it into a new folder and run `MeleeUnlockedLauncher.exe`. It is upstream's official 1.0.78 Windows package with this fork's builds put in: the Source Port (`melee_source.exe`, `melee_game.dll`), its build for processors without AVX2 (included, not downloaded), the launcher, the F1 translations (`lang/`) and the Stage Builder (`StageBuilder/`). Everything else, including the older Static Recomp engine (`melee_port.exe`) and the DLSS, XeSS and shader files, is upstream's 1.0.78 as shipped. Not code-signed.

You need your own Melee NTSC 1.02 disc image. None is included.

## Good to know
- **Tested:** automated checks only. CI built the game library, host and launcher for Linux and Windows (AVX2 and SSE2), the Stage Builder kit, and the Linux tar.gz and AppImage. The exe is checked on a Windows runner (install, update, move, uninstall, in-use, and every file of the zip unpacked byte for byte). The launcher's own fork update has not been run on Windows. Not play-tested.
- **Source:** tag `1.0.81` is `main` at e060e83, which CI built as it is. Linux was built on Ubuntu 24.04 with GCC 14; the Lab view's fighter packs are upstream's `content-1` download, as in the official build.
- **License:** GPL-3.0-or-later. The overlay files in `StageBuilder/` are data under PolyForm Noncommercial 1.0.0 (`StageBuilder/LICENSE.md`).
