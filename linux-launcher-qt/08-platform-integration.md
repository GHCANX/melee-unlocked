# 08. Languages, colour, links, desktop and controller

Read `README.md` and `00-architecture.md` first. Needs phase 03 merged. Can run alongside 05, 06 and 07.

## Goal

The smaller Windows features that make the launcher feel finished: translations, the accent colour picker and
looks, `meleeunlocked://` links, desktop integration, the custom rail picture, controller navigation and the
easter egg.

## 1. Languages

Reference: `port/app/launcher_lang.h`, `launcher_lang_en.inl`, `lang/*.txt` (de, es, fr, ja, ko, pt-BR, ru, zh-Hans),
`pick_language` and `set_language` in `launcher.cpp`.

- The language button is in the sidebar's tools row and at the right of the status line (phase 03).
- `launcher_lang.h` includes `<windows.h>` once. Guard that include so the header builds on Linux without the
  compat layer, or move the Windows-only part into `launcher.cpp`.
- Wrap every user-facing string in the Qt launcher with `launcher::lang::tx()` (and `fill()` for `{name}`
  placeholders). Do not use Qt's `tr()`/`.ts` system; the project already has its own files.
- Language menu: "Automatic (this PC's language)" plus each file in `lang/`, saved as
  `language=`. Automatic reads `QLocale::system()`. Changing language rebuilds the page texts without a restart.
- Fonts: CJK and Cyrillic need glyphs that Source Sans does not have. Add fontconfig fallbacks
  (`QFont::insertSubstitutions` with "Noto Sans CJK JP", "Noto Sans", "DejaVu Sans") instead of shipping large
  fonts.
- Acceptance: each language renders on the Play, Replays and Mods pages with no missing glyph boxes and no
  clipped text at 720×480.

## 2. Accent colour and looks

Reference: `launcher_theme_picker.inl` (HSV wheel and hex input), `launcher_theme.h` (`tint_all`: Navy, My colour,
Dark), `show_look_menu` and `apply_look` in `launcher.cpp`, `launcher_melee_look.{h,cpp}`,
`launcher_melee_assets.{h,cpp}`.

- `qt/widgets/ColorWheel.{h,cpp}`: a popover with an HSV wheel, a value slider, hex input and the three background
  choices. It recolours live and saves `accent=` and `tintall=`.
- "Classic, Melee font" look: `launcher_melee_assets.cpp` reads the hand pointer, the rules-box button frame and
  the menu font from the player's disc. It uses `windows.h` only for types. Make it return RGBA buffers, then draw
  with them in Qt: a nine-slice `QPixmap` for button frames, a custom `QCursor` for the hand, and a glyph atlas for
  text. Save `look=`, `pointer=` and `pointer_left=`.
- The look menu, as `show_look_menu` on Windows: "Brawl Online by sarahkittyy" (the default, from phase 03),
  "Classic" and "Classic, Melee font", then the pointer choices and the colour. In Brawl Online, the wheel sets
  `skincolor=` and the palette follows the OKLCH rules. In the Classic looks it sets `accent=` and `tintall=`.
  The Classic looks use the Classic palette and the rail from the older plan (wordmark, nav at `NAV_Y = 152`,
  Bailey), drawn by `paint_rail` on Windows. They come after the Brawl Online pages work.

## 3. `meleeunlocked://` links and desktop entry

Reference: `register_link_scheme`, `link_play_mode`, `hand_link_to_running_game` and `adopt_running_game` in
`launcher.cpp`.

- `tools/package_linux_release.py`: the generated `MeleeUnlocked.desktop` gets `Icon=` (an absolute path filled in
  by an install step, or `meleeunlocked` with the icon copied to `~/.local/share/icons/hicolor/256x256/apps/`),
  `MimeType=x-scheme-handler/meleeunlocked;`, `StartupWMClass=MeleeUnlocked` and `Exec=... %u`.
- First start: offer "Add Melee Unlocked to your applications menu" once. On yes, copy the `.desktop` file and
  icon into `~/.local/share/`, then run `update-desktop-database ~/.local/share/applications` and
  `xdg-mime default MeleeUnlocked.desktop x-scheme-handler/meleeunlocked`. Never write outside the home folder.
- `main.cpp`: when `argv[1]` starts with `meleeunlocked://`, parse it with the Windows logic. If a launcher
  instance is already running, forward it through a `QLocalServer` named per user, then exit. If a game is running,
  hand the request to it through `User/open-request.json`.
- Acceptance: `xdg-open meleeunlocked://play/<mode>` from a browser opens the launcher and starts that mode. A
  second launcher start focuses the first window instead of opening another.

## 4. Custom rail picture

- Clicking Bailey opens a file dialog for PNG, JPEG, BMP or GIF. Copy the file to `rail-image.<ext>` in the game
  folder (the Windows name). Load it with `QImage`, fit it as `paint_rail` does, and offer "Use Bailey again".

## 5. Controller navigation and easter egg

Reference: `launcher_pad.{h,cpp}`, `launcher_egg.{h,cpp}`, `port/runtime/gx/walter_egg.h`,
`port/linux/gc_adapter.cpp`.

- Split `launcher_pad.cpp` into input sources and the pointer logic. On Linux, read the official GameCube adapter
  through libusb (reuse `port/linux/gc_adapter.cpp`) and other pads through SDL2 GameController (SDL2 is already a
  dependency).
- The stick or D-pad moves Melee's hand pointer over the window (draw it as an overlay widget). A clicks through
  `QTest`-style synthetic mouse events on the widget under the pointer. B is Escape, Start is Enter, and the
  C-stick scrolls.
- Release the adapter whenever the window loses focus or a game starts, so the game always gets it.
- Port the easter egg: Up Up Down Down Left Right Left Right, then B A for Bailey or A B for Walter, bouncing
  sprites painted on a transparent overlay, draggable, Esc clears them.
- Acceptance: the whole Play page can be used with a GameCube controller only, and the game still sees the
  adapter when started from the launcher.

## As built (2026-12-11)

**Languages.** `core::lang` (`core/lang_core.cpp`) loads `lang/<code>.txt` with the shared `launcher_lang.h`, from
`language=` or the desktop's language, and looks strings up by their English wording as Windows does. Qt draws
through `theme::L10` / `L10a`; core's joined status texts ("Not installed | Off") are translated part by part, and
"Latest v2d r4" uses the Windows line "Latest {version}". Changing language saves `language=` and starts the
launcher again (Windows does the same; the plan's "without a restart" was dropped to match it). Fonts: Barlow, then
fontconfig's Noto Sans CJK JP/SC/KR, Noto Sans, Droid Sans Fallback and DejaVu Sans. Checked at 720×480 on Play,
Replays and Mods in de, ja, ru and zh-Hans: no boxes, nothing clipped. Korean needs a Hangul font
(`fonts-noto-cjk`); a machine with only Droid Sans Fallback shows boxes, as Windows would without Malgun Gothic. The
package notes should list it.

**Look menu and colour.** The palette tool opens Windows' Look menu: Look (Brawl Online checked; the two Classic
looks shown greyed, see below), Launcher color, and Language. Launcher color is `qt/ColorWheel.cpp`, the Windows
picker at its sizes (wheel, brightness bar, hex code, Apply): the whole launcher recolours while dragging, Apply
saves `skincolor=`, Esc or a click elsewhere puts the old colour back. The Background row (Navy, My color, Dark)
belongs to the Classic looks and is left out with them.

**Links and one launcher.** `core::links` (`core/links_core.cpp`) is Windows' `link_play_mode` and
`hand_link_to_running_game`: `meleeunlocked://play/<ranked|unranked|doubles|ranked-doubles|friends>` starts the game
with `--open-mode`, plus `--open-char <your first main>` for Ranked and Unranked; with the game open it writes
`User/open-request.json` (`{"mode","char","at"}`) instead. `main.cpp` keeps one launcher per player and folder
(`QLocalServer` `melee-unlocked-<uid>-<folder hash>`, user-only): a second start hands its link, or "show", to the
open one and quits. Windows opens a second launcher instead; the plan asked for one window.

**Desktop entry.** `qt/DesktopEntry.cpp`: after the start-up prompts, the launcher asks once "Add Melee Unlocked to
your applications menu?" (`desktopoffer=1` saved either way). Yes writes
`~/.local/share/applications/MeleeUnlocked.desktop` (absolute `Exec="…" %u`, `Path=`, `Icon=meleeunlocked`,
`MimeType=x-scheme-handler/meleeunlocked;`, `StartupWMClass=MeleeUnlocked`) and the 256 px icon, then runs
`update-desktop-database` and `xdg-mime default`. Later starts rewrite it when the folder moved. The packaged
`MeleeUnlocked.desktop` passes `%u` and has the same keys. Test runs never ask.

**Rail picture.** A click on Bailey: "Choose a picture..." (PNG, JPEG, BMP, GIF; copied to `rail-image.<ext>`) and
"Bring back Bailey", Windows' words and file names. Loaded at up to 360×600, drawn at half that.

**Controller and the egg.** `core::pad` (`core/pad_core.cpp`) reads the official adapter through the game's own
`port/linux/gc_adapter.cpp` (libusb), else the first SDL2 game controller, only while a launcher window is active
and no game runs; otherwise it shuts the adapter so the game can claim it. `qt/PadInput.cpp` moves Melee's hand
(from the disc; a plain pointer without one) over the window with Windows' curve and speed, sends A as a click to
the widget under it, B as Escape, Start as Enter, and the C-stick as the wheel. Wayland lets no program move the
mouse pointer or place its own top window, so the hand is drawn inside the launcher window; in a menu or a dialog
the D-pad and stick are the arrow keys. `qt/EggOverlay.cpp` ports `launcher_egg.cpp` (same detector, paths, motion,
sling, pictures and outline colours): the code on the keyboard or the controller, faces grabbed with the mouse or
the hand, Esc clears.

A game started outside this launcher (a `--play` start, another copy) counts too: `core::game::running_anywhere`
looks for a `melee_source` process, from this folder for links and Play, from anywhere for the adapter (Windows
looks for a game window). Found with the real release: before it, a link started a second game.

libusb is optional in the build: without `libusb-1.0` (the Ubuntu 24.04 build image has none) the launcher reads
controllers through SDL2 only.

**Tests.** 7/7 ctests on Qt 6.8, Qt 6.4.2 (Ubuntu 24.04 container) and ImGui; `linux_launcher_core_test` adds
`language=` loading and `meleeunlocked://` parsing. Real runs, on X11 and Wayland unless noted:
- Colour: the picker driven through the real menu; live recolour, Esc restores and saves nothing, Apply saves
  `skincolor=` with unknown lines kept. (Wayland opens a popup only for a real input event, so the harness's
  synthetic menu works there only some of the time.)
- Links: with the built launcher and a stand-in game that records its arguments: a second start brings the first
  forward (0.09 s); `meleeunlocked://play/ranked` starts `--open-mode ranked --open-char 2`; with the game open,
  links (any case) write `open-request.json`; `xdg-open` through the installed entry does the same. One launcher.
- Desktop entry: the question answered Yes writes the entry, icon, mime cache and handler under `XDG_DATA_HOME` /
  `XDG_CONFIG_HOME` (scratch folders in the test).
- Rail picture: a JPEG photo as `rail-image.jpg` at 1264×711 and 720×480; Bring back Bailey through the menu.
- Controller (simulated states through `PadInput::feed`): the code summons Walter; the hand moves onto Spectate and
  A opens it; the program exits cleanly with the adapter reader started (it hung before `core::shutdown` released it).
Screenshots: `screenshots/phase08/`.

**Not done.**
- The Classic and "Classic, Melee font" looks (their palette, rail and the Melee hand as the mouse pointer) and the
  pointer choices. The menu shows the looks greyed.
- Beta chat options from the Look menu (chat tabs in the rail, chat timestamps): those Beta features are not built.
- No controller was attached here: the controller code was tested with simulated input only, and the keyboard code
  could not be typed in the harness (its window never has keyboard focus).
