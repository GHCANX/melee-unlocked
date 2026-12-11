# 06. Mods page and mod manager

Read `README.md` and `00-architecture.md` first. Needs phase 03 merged. Can run alongside 05, 07 and 08.

## Goal

The Mods page matches Windows: the community mod catalog with verified one-click installs, an On/Off switch per
mod, the player's own discs and saves, music packs, and the language and skin entry points. Linux today only
lists files in `Mods/Discs` and `Mods/Saves`.

Reference: `port/app/launcher_mods.inl` (top comment explains the install flow), `launcher_mod_catalog.{h,cpp}`
(Win32-free parsing and routing), `mods-catalog.json` and `mods-catalog-2.json` at the repo root,
`port/runtime/host/mod_scan.{h,cpp}`, `port/runtime/host/disc_music_export.h`, `port/runtime/host/mod_profile.h`.

## Files

- New shared file: `port/app/launcher_mod_install.{h,cpp}`. Move the non-drawing half of `launcher_mods.inl`
  here: catalog fetch, GitHub release lookup, download with the pinned SHA-256 and GitHub digest check,
  free-space check, unpack (7-Zip), the xdelta3 patch of the player's MD5-checked vanilla disc, output hash
  check, copy into `Mods/Discs` or `Mods/Saves`, `links.txt`, Update, Remove, enable/disable, and the 20XX music
  export. Process launch and HTTP go through a small interface (`Runner`, `Http`) with a Win32 implementation for
  Windows and a POSIX/libcurl one for Linux. Windows must include and use this file, so both launchers keep one
  implementation.
- New: `qt/pages/ModsPage.{h,cpp}`, `qt/widgets/ModRow.{h,cpp}`, `qt/widgets/Switch.{h,cpp}`
- Edit: `core/` mods area (wrap the shared installer, progress and cancel), `port/linux/launcher/CMakeLists.txt`
  (add the shared files and `mod_scan.cpp` if the launcher needs the game's scan).
- Packaging: `tools/package_linux_release.py` already copies `7zr` and `xdelta3` into `tools/`. Make the Linux
  runner use `<game>/tools/7zr` and `<game>/tools/xdelta3`, and fall back to the system ones.

## Steps

1. Do the shared split first, on Windows-compatible code. Build and test Windows before touching Qt.
2. **Catalog list.** One row per catalog mod: name, credits ("By the Akaneia team"), license, installed version
   or "Not installed", "Latest {version}", status line, and buttons: Get, Update, Remove, Open download page,
   project page. Show a green check and an On/Off switch when installed ("On. It starts with the game." /
   "Off. The game starts without it.").
3. **Progress.** Show the installer's steps inline in the row, with the Windows wording ("Checking the official
   release...", "Downloading...", "Checking the download...", "Building the modded disc from your Melee disc...",
   "Checking the finished disc...", "Copying into Mods...") and a Cancel button ("Cancelled. Nothing was
   installed.").
4. **Your own files.** "Add file..." and drop support for `.iso`, `.gcm`, `.rvz`, `.wia`, `.gci` and verified
   archives. Show the existing list of discs and saves with Play, which uses today's `play_mod` arguments. RVZ and
   WIA unpack with progress, as today.
5. **Mods requiring Static Recomp** (`needs_engine`): show "Not supported yet" on Linux instead of Get, with the
   Windows tooltip text.
6. **Music packs:** list `MusicPacks/`, and add the 20XX Hack Pack music export when that disc is installed.
7. **Links:** "Choose skins" and "Skins and stages" open the game's settings window on the mods tab (as today).
   Keep the Stage Builder block that is on the Linux page today.
8. Keep `--play --mod <name>` working against the new install layout.

## Acceptance

- [ ] Get, Update, Remove and On/Off work on Linux for every catalog entry that does not need Static Recomp
      (at least Training Mode CE, Akaneia if Source Port supports it, SHFFL, Perfect Pivot). The output hash
      matches the catalog.
- [ ] A wrong download (bad hash) is refused and nothing is left in `Mods/`.
- [ ] No game data is downloaded or stored by the launcher; only official mod releases and the player's own disc
      are used.
- [ ] The Windows mods page works unchanged on top of the shared installer, and its tests pass.
- [ ] Screenshot of the page with one mod installed, one installing and one not installed, next to Windows.

## As built (2026-12-10)

- `port/linux/launcher/core/mods_core.cpp`: the Linux half of `launcher_mods.inl` (no drawing), compiled with compat.
  It reuses `launcher_mod_catalog.cpp`, `mod_scan.cpp` and `mod_profile.cpp` unchanged. The built-in catalog and
  plugin list are read out of `launcher_mods.inl` at build time (`extract_mod_catalog.py`, JSON-checked), so both
  launchers carry one list; the published `mods-catalog-2.json` replaces it when it answers (keeping old notes
  and credits, as Windows does).
- `core::mods` in `launcher_core.h`: `cards()` (each card's lines, tones and five button plans with the Windows
  labels), `press(id, slot)`, `install_file`, `link_file`, `rescan`, `footer`, `summary`, `busy`. Jobs run on
  worker threads with a cancel flag per mod ("Cancelling...").
- `qt/pages/ModsPage.{h,cpp}`: the Windows layout (126 px cards, the five button places, the On/Off box, the
  footer row "Open Mods folder", "Use it where it is", "Refresh"). Files dropped on the window: `.zip`, `.7z`,
  `.xdelta` and `.gci` always go to Mods; on the Mods page a disc is a mod disc too. Elsewhere a disc is the game
  disc, as before.
- The Game page's mods line is the real summary ("Mods (2) active: Akaneia, 20XX TE").

Where Linux differs from Windows, on purpose:

- **Tools.** The catalog pins Windows `xdelta3.exe` and `7zr.exe`, which can never match on Linux. The Linux path
  uses `<game>/tools/xdelta3` and `tools/7zr`, else the system's `xdelta3` and `7zz`/`7zr`/`7za`/`7z`, and checks
  the pinned patch sha256 before and the official output hash (`output_md5`, `output_sha256`) after. A catalog
  row without an output hash is never installed on Linux. Zip archives unpack with `host::updater`.
- **The game disc check.** A disc whose whole-file MD5 is not the redump's but whose game files the scanner
  identifies as untouched 1.02 is accepted (the output hash still has to match). Seen in practice: the local
  "(Rev 2)" dump here builds the exact official Akaneia disc.
- **One engine.** Only the Source Port: the 20XX Hack Pack and Melee 3D (every build Static Recomp only) show
  "Not supported yet". Akaneia and ACE are offered; the scan decides once a build is installed.
- **Plugins** (SHFFL, Perfect Pivot) are Windows DLLs: listed with "Not supported yet" and their Project page.
- The Stage Builder card stays (links only).

Tests:

- `linux_launcher_core_test` `test_mod_manager`: card labels, the built-in switch writing `melee103` while keeping
  other lines, and a patch that is not the catalog's refused with nothing new in `Mods/`.
- `linux-launcher-qt/dev/launcher-only/mods_probe`: the core mod manager without a window, for real files.
- Real data (no network): 20XX TE v2d r4 (`.gci`, catalog sha matches) installs, toggles, plays and removes;
  Akaneia Builder 1.0.1 (`.7z`, catalog sha matches) builds the official disc in 53 s through system 7z and
  xdelta3 and lands in `Mods/Discs/akaneia.iso`, nothing left in `.downloads`; the same archive against a modified
  disc is refused; an unrelated zip is refused; linking an Akaneia disc in place is detected as Akaneia 1.0.1;
  Play passes `--mod-iso`, each switched-on TE as `--mod-gci`, and `--card-dir User/GC/Mods/<key>`.
- Not tested: Get (needs a GitHub download, which needs the user's go-ahead), RVZ/NKit drops, Choose skins with a
  real skin disc, the 20XX Hack Pack music export.

Screenshots: `screenshots/phase06/` (`wl-mods`, `x11-mods`, `wl-game-mods-summary`).
