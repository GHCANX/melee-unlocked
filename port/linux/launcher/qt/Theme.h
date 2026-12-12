// The Brawl Online look's colours, fonts and drawing helpers (launcher_skin.cpp palette(), fonts(), box(), dot(),
// icon(), tx(), hline(), grain()), for QPainter. Coordinates are Windows' 96-dpi mockup units, used as Qt's
// device-independent pixels (00-architecture.md rule 5).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QColor>
#include <QFont>
#include <QImage>
#include <QRectF>
#include <QString>

class QPainter;

namespace theme {

// The palette made from the look colour (launcher_skin_palette.h), plus the fixed colours.
struct Palette {
  QColor page, page_top, shell, raised, line_strong, accent, accent_hi, accent2, rim, soft_shell, soft_page;
  QColor text{233, 233, 233}, text2{180, 180, 180}, dim{147, 147, 147};
};
const Palette& pal();
void set_skin_color(QRgb rgb);           // rebuilds the palette
inline const QColor kOk{0x74, 0xC2, 0x7A};
inline const QColor kAmber{0xD9, 0xA4, 0x41};
inline const QColor kLiveRed{0xE5, 0x53, 0x4B};
QColor darker(const QColor& c, double f);   // each channel times f (frame_button's dark buttons)

// Windows draws in Segoe UI; Linux uses Barlow from the repo (port/runtime/gx/ui_sources/redesigned/assets/fonts,
// OFL). Sizes are Windows' lfHeight pixel sizes. Call load_fonts() once after QApplication.
void load_fonts();
// Fusion with the palette's colours, so stock widgets and dialogs (Send logs, menus, tooltips) are never Qt's grey.
void apply_app_style();
enum class Face { F11, F11b, F12, F13, F13b, F15, F30 };
QFont font(Face face);
QFont font_px(double px, int weight);    // any size: QFont::Normal, DemiBold, Bold

// Rounded boxes as GDI+ draws them: antialiased, a 1 px border inside the rect.
void fill_box(QPainter& p, double x, double y, double w, double h, double r, const QColor& c);
void line_box(QPainter& p, double x, double y, double w, double h, double r, const QColor& c);
void hline(QPainter& p, double x, double y, double w, const QColor& c);
void dot(QPainter& p, double cx, double cy, double d, const QColor& c);
// The skin's icons (launcher_skin_icons.inc, a 24x24 grid), filled at `px` size.
enum Icon { I_EYE, I_PLAY, I_FILM, I_MODS, I_BUILD, I_GEAR, I_PALETTE, I_BUG, I_PEOPLE, I_RULES, I_SEARCH, I_FRIEND,
            I_PERSON, I_GLOBE, I_DISCORD };
void icon(QPainter& p, Icon id, double x, double y, double px, const QColor& c);
// Plain text from its top-left (tx()): elided to maxw when given, aligned inside it. Returns its full width.
double tx(QPainter& p, const QString& s, double x, double y, const QFont& f, const QColor& c, double maxw = 0,
          Qt::Alignment align = Qt::AlignLeft);
double text_width(const QFont& f, const QString& s);
// Word-wrapped, centred text in a box (the empty states).
void tx_wrap(QPainter& p, const QString& s, const QRectF& r, const QFont& f, const QColor& c);
// The launcher's language (core::lang, the Windows lang/*.txt files, matched by the English wording). tx(),
// tx_wrap(), text_width() and Melee text translate what they draw, as Windows' tx() and mt() do; widgets use L10().
QString L10(const QString& english);
// A Qt format ("%1 in queue"): looked up as Windows words it ("{} in queue"), then given back with %1, %2 for .arg().
QString L10a(const QString& format);
// The page's noise: a 64x64 tile of faint white specks, the same sequence as Windows.
const QImage& grain_tile();

}  // namespace theme
