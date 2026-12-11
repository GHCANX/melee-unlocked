# 03. Window shell, theme and the Brawl Online frame

Read `README.md` and `00-architecture.md` first. Needs phase 02 merged.

## Goal

The Qt launcher's frame looks like the Windows launcher's default look, Brawl Online: a 216 px sidebar, the page,
a 272 px Online/Friends rail on the right and the status line, with the same palette and Melee's own font, at
every DPI. Pages are still placeholders, and the rail shows its empty states until phase 07 fills it. This phase
fixes the "styled poorly" complaint.

Reference: `port/app/launcher_skin.{h,cpp}`. Read `palette`, `oklch_of`, `fonts`, `box`, `dot`, `icon`, `mt`,
`frame_button`, `avatar`, `sidebar`, `rail`, `status_line_bar`, `grain` and `paint`. Then read
`port/app/launcher_melee_look.{h,cpp}` and `launcher_melee_assets.{h,cpp}` (Melee's font and button frame from the
disc), and `show_skin` and `skinsize=` in `port/app/launcher.cpp`. For the stock widgets, read `port/app/launcher.cpp`:
its palette `#define`s, `vgrad`, `round_rect`, `draw_text`, `draw_button` and the `CreateFontIndirectW` block in
`wWinMain`.

PRs: (a) the theme maths split and `Theme`, (b) Melee text from the disc, (c) the frame: sidebar, rail placeholder
and status line.

## Files

As built (2026-12-10):

- New shared file: `port/app/launcher_skin_palette.h`, the OKLCH palette from `launcher_skin.cpp` on a plain
  `struct Rgb`, with its test `port/tests/launcher_skin_palette_test.cpp` (ctest `linux_launcher_skin_palette`).
  It gives the same result as the Windows code for every value checked. Windows still has its own copy; switching
  `palette()` to call the shared header is a follow-up for when a Windows build can check it.
- `port/linux/compat/windows.h`: `BITMAPFILEHEADER` and `BITMAPINFOHEADER`, so core compiles
  `port/app/launcher_melee_assets.cpp` unchanged (it reads the font and the rules box from the disc).
- Core: `core::look` (`skin_color`, `skin_size`, `melee_art`) and the `skincolor=` and `skinsize=` keys, read and
  written in the Windows format (`skinsize=W,H`, 948..8000 by 420..5000; `skincolor=#RRGGBB`).
- Qt: `Theme.{h,cpp}` (palette, fonts, `fill_box`, `line_box`, `hline`, `dot`, `icon`, `tx`, `grain_tile`, the
  application palette on Fusion), `MeleeText.{h,cpp}` (`mt`, `mw` and `melee_look::button`), `SkinPaint.h` (one
  paint and its click targets), `Sidebar.cpp`, `FriendsRail.cpp`, `StatusLine.cpp`, `SkinCanvas.{h,cpp}` (the frame
  as one widget, with the launcher pages beside the compact sidebar) and `MainWindow` (state from core, clicks).
- Fonts: Barlow Medium, SemiBold and Bold from `port/runtime/gx/ui_sources/redesigned/assets/fonts/` stand in for
  Segoe UI. The release already ships `licenses/barlow-OFL.txt`. No Source Sans download was needed.
- `resources.qrc`: the icon, `bailey_cut.bmp` and the Barlow fonts. The icons are the vector outlines shared with
  Windows (`launcher_skin_icons.inc`), drawn with `QPainterPath`.
- Not needed: separate `FrameButton`, `AccentButton` and `FlatButton` widgets and `style.qss`. The frame paints its
  buttons as Windows does, and stock widgets take the application palette. Phase 04 adds widgets if its pages need
  them.

## Steps

1. **Fonts.** Load the embedded fonts with `QFontDatabase::addApplicationFont`. Define the Windows faces in
   pixel sizes, as device-independent pixels: body 12 px, small 11 px, nav 14 px semibold, label 10 px bold
   with 1 px letter spacing and upper case, big 21 px, mono 11 px. Set the body face as the application font.
   Never fall back to Qt's default.
2. **Theme.** `Theme` builds the Brawl Online palette from `skincolor=` (through `core::settings`) with the shared
   OKLCH header, and keeps the Classic palette from `00-architecture.md` for phase 08. It gives the painting
   helpers: `box(p, rect, radius, fill, border)`, `vgrad(QPainter&, QRect, top, bottom)`, `dot(p, x, y, colour)`
   (the 7 px status dot), the line icons from `icon()` and `text(p, rect, string, font, colour, flags)` with
   elide. Build a `QPalette` and `style.qss` from the same values for stock widgets: QLineEdit (accent border on
   focus), QCheckBox (accent tick), QComboBox, QScrollBar (thin, dark), QToolTip and QMenu.
3. **Melee text.** `MeleeText` draws text the way `mt()` does: Melee's menu font from the player's disc
   (`launcher_melee_assets`) as a glyph atlas, shrinking to 60% before it ever cuts text short, with the slant
   for page titles. With no disc or no art, it uses the same fallback as `mt()`: a semibold face at 0.62 of the
   size. Button frames use the disc's rules-box frame as a nine-slice pixmap, like `frame_button`.
4. **Main window.** The window is 1264×711 (the mockup's size), remembered as `skinsize=` with the same limits as
   Windows (at least 948×420). Columns: the sidebar (216 px), the page, the friends rail (272 px). Fill the page
   with its gradient and `grain()`.
5. **Sidebar** (`Sidebar::paintEvent`, a port of `sidebar()`):
   - The title "Melee Unlocked" in Melee's font at the top.
   - Nav items in this order and with these names: Play, Spectate, Game, Replays, Mods, Build. Each has its icon,
     at y = 52.5 + 40 × i, 191×40, 7 px radius. Selected items get the raised fill and the Melee button frame;
     hovered items get the raised fill. Spectate shows the number of live matches at its right once phase 07
     has data.
   - "Try the Beta lobby" or "Leave the Beta" under the nav when `launcher::beta::kShips` is on (`lobbybeta=`).
   - Your card: the YouGame name and the mains picture (`avatar()`). Clicking the card opens your YouGame page,
     and clicking the picture picks your mains (phase 07).
   - Bailey (or `rail-image.*`, phase 08) above the card. Clicking her opens the picture picker in phase 08; for
     now it does nothing.
   - The tools row at the bottom: Settings (`core::game::open_settings`), look and colour (phase 08), Send logs,
     and language (phase 08). Linux no longer needs a Help item, because Send logs is here.
   - Keyboard: Up and Down move between items, Enter opens one. Each item has an accessible name.
6. **Friends rail** (`FriendsRail`, a port of `rail()`): the "Online N" and "Friends N" tabs with the accent
   underline, and the list below them. Until phase 07 it shows the Windows empty states, for example "Sign in to
   see who's online."
7. **Buttons.** `AccentButton`: a vertical accent gradient (theme `top()` to `bottom()`), `pressed()` when down,
   on-accent text, 8 px radius, glow border on focus. Use it for PLAY and selected segments. `FlatButton`: BTN
   fill, BTN_BORDER border, BTN_DOWN when pressed, DIM text that turns TEXT on hover. Disabled buttons use the
   muted colours from `paint_play`'s "not installed" branch.
8. **Icon.** `QApplication::setWindowIcon` with the icon PNG set. Set `setDesktopFileName("MeleeUnlocked")` so
   Wayland compositors match the `.desktop` file (phase 08 adds its `Icon=`).
9. **Status line** (`StatusLine`, a port of `status_line_bar()`), under Play and Spectate: Slippi, YouGame, mods,
   version, "Launch with YouGame extension", language and update, in Melee's font, each with its dot where Windows
   has one. Each part is clickable, with a hover underline. Phase 04 wires the clicks. On other pages, the core
   status text (`core::status::text()`) stays in a small line, as today.

## Acceptance

- [x] Screenshots at 100%, 125% and 200% under X11 and Wayland are in `screenshots/phase03/`. They are renders of
      the window itself (`QWidget::grab` on the real platform), because GNOME on Wayland blocks screenshots of other
      windows. Text is drawn at device resolution. Still to do: put them side by side with Windows Brawl Online
      screenshots (none are available here) and take window shots with decorations on a real desktop.
- [x] Melee's font comes from the disc when one is set (checked with a 1.02 disc: 92 glyphs, the 48x32 rules box).
      Without a disc, the semibold fallback is used and nothing is cut off (`wl-nodisc-play.png`).
- [ ] No Qt default grey: the application palette covers stock widgets and dialogs. Menus, combo popups and scroll
      bars only appear once later phases add them, so check again then.
- [x] Works the same under X11 and Wayland, at 125% and 200% scale; below 1264x560 the frame scales down as on
      Windows (`wl-small-spectate.png`). 150% has not been checked.
- [x] The look colour saved by Windows (`skincolor=#RRGGBB`) gives the same palette (shared header and its test).
- [ ] The Windows launcher builds and looks the same: Windows files are not changed in this phase (the shared
      palette header is new, and `launcher_melee_assets.cpp` is unchanged). Not built here.

Still open, for later phases: the press effect on clicks; the Spectate live count, your card's avatar picture
and tier badge, and the rail list (phase 07); the look menu, the rail picture and language (phase 08);
Slippi and What's new clicks in the status line (phase 04); accessible names for the painted sidebar items.
