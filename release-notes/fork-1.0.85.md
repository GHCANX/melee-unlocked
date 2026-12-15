Fork release **1.0.85** of `GHCANX/melee-unlocked`, synced with upstream **Melee Unlocked 1.0.85**.

## What's new since 1.0.83
- **Replays page — Highlights view & Clip Export** (#30): new **Games | Highlights** switch on both the Windows and Linux Qt launchers listing combos, kills, zero-to-deaths, and edgeguards across your two-player replays (cached in `User/highlights-cache.json`). Filter by kind, minimum hits, or **Only mine**; **Watch** jumps straight to the highlight (`--replay-start-frame`) and **Export clip (MP4)** renders just that moment (`--replay-start-frame` + `--replay-end-frame`) to your Videos folder. Translated into all 8 launcher languages.
- **Stage Builder — 3 more base stages** (#31): **Dream Land (N64)**, **Yoshi's Story**, and **Fountain of Dreams** join Battlefield and Final Destination as Stage Builder base stages (joined in memory from your own retail disc; online custom stages stay BF/FD).
- **Stage Builder — full physics-stage features** (#33): pendulum camera follow & bat SFX, crumbling tile countdown digits + tumble/unfold animations, eased Barrel Roll spin, Seesaw barrel cannons, and Rope Bridge drifting cloud + stretching planks. All six bundled default stages repacked.
- **Unified launcher-driven game language** (#32): the game's language now follows the launcher's language picker directly (Japanese launcher gives the Japanese game; all other languages give English) and removes the redundant F1 settings row.

From upstream 1.0.80–1.0.85 (#34, #35):
- Discord-style launcher chat (edit, reply threads, translate, quick reactions, full multi-line paste, friend notifications) and compatibility audio mode.
- Faster launcher rendering + GPU acceleration option, chat on the main menu, character icons, and improved settings clicks/typing.
- MeleeVS rotation for 5–6 players, no auto-update while the game runs, quiet D3D12 exit, Shift+F12 Send logs, and Linux disc picker on Play when no disc is chosen.

Still here: Custom stages view with 6 curated stages included, custom stage replays, Linux launcher chat scrollback / emoji picker / wide layout / Leaderboard page, Windows one-file `.exe` installer with fork updates, full-size MP4 replay export, in-game translations across Esc/Practice/chat/lobby, Linux AppImage, and Stage Builder.

## Downloads
- **Linux:** `MeleeUnlocked-1.0.85-linux-x86_64.tar.gz` (unpack, then run `MeleeUnlocked` in its folder) or `MeleeUnlocked-1.0.85-x86_64.AppImage`. Qt and every library are bundled. For the GameCube adapter, see `51-melee-unlocked-gc-adapter.rules` in the folder, or run the AppImage with `--install-udev-rules`.
- **Windows, one file:** `MeleeUnlocked-1.0.85-win64.exe`. Run it: the first time it unpacks into `%LOCALAPPDATA%\MeleeUnlocked\Game`, adds a **Melee Unlocked** shortcut to the Start menu and starts the launcher; later runs start the launcher straight away. An install from an earlier fork exe is offered this one by its launcher, or run this exe over it. Your settings, saves, replays and mods there are never overwritten. Uninstall from **Settings > Apps**. Not code-signed: SmartScreen may say "Windows protected your PC" (choose **More info**, then **Run anyway**).
- **Windows zip:** `MeleeUnlocked-1.0.85-win64.zip`, the same files: unpack it into a new folder and run `MeleeUnlockedLauncher.exe`. It is upstream's official 1.0.85 Windows package with this fork's builds put in: the Source Port (`melee_source.exe`, `melee_game.dll`), its build for processors without AVX2 (included, not downloaded), the launcher, translations (`lang/`), and Stage Builder (`StageBuilder/`). Everything else, including the older Static Recomp engine (`melee_port.exe`) and the DLSS, XeSS and shader files, is upstream's 1.0.85 as shipped. Not code-signed.

You need your own Melee NTSC 1.02 disc image. None is included.

## Good to know
- **Tested:** automated checks only. CI built the game library, host, and launcher for Linux and Windows (AVX2 and SSE2), the Stage Builder kit (all 5 base stage overlays), and the Linux tar.gz and AppImage. Before publishing, each package (tar.gz, AppImage, Windows zip) is verified by `check_release_folder.py` to carry every feature, and the Windows `.exe` is verified on a `windows-2022` runner (install, update, uninstall, and byte-for-byte unpack match).
- **License:** GPL-3.0-or-later. The overlay files in `StageBuilder/` are data under PolyForm Noncommercial 1.0.0 (`StageBuilder/LICENSE.md`).
