// SPDX-License-Identifier: GPL-2.0-or-later
#include "Theme.h"
#include "launcher_core.h"

#include <QRegularExpression>
#include "launcher_skin_palette.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPalette>
#include <QStyleFactory>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cstdint>

namespace theme {
namespace inc {
#include "launcher_skin_icons.inc"   // kIcons[]: plain float data shared with Windows (its own enum of the same order)
}  // namespace inc
static_assert(int(I_DISCORD) + 1 == int(inc::I_COUNT), "theme::Icon follows launcher_skin_icons.inc");
namespace {

QColor qc(launcher::skin_palette::Rgb c) { return QColor(c.r, c.g, c.b); }
Palette g_pal;
bool g_pal_made = false;
QString g_regular = QStringLiteral("Barlow"), g_semibold = QStringLiteral("Barlow");
}  // namespace

void set_skin_color(QRgb rgb) {
  const auto P = launcher::skin_palette::make({(uint8_t)qRed(rgb), (uint8_t)qGreen(rgb), (uint8_t)qBlue(rgb)});
  g_pal.page = qc(P.page); g_pal.page_top = qc(P.page_top); g_pal.shell = qc(P.shell); g_pal.raised = qc(P.raised);
  g_pal.line_strong = qc(P.line_strong); g_pal.accent = qc(P.accent); g_pal.accent_hi = qc(P.accent_hi);
  g_pal.accent2 = qc(P.accent2); g_pal.rim = qc(P.rim); g_pal.soft_shell = qc(P.soft_shell); g_pal.soft_page = qc(P.soft_page);
  g_pal.text = qc(P.text); g_pal.text2 = qc(P.text2); g_pal.dim = qc(P.dim);
  g_pal_made = true;
}
const Palette& pal() {
  if (!g_pal_made) set_skin_color(qRgb(0x4C, 0x5F, 0xD5));
  return g_pal;
}
QColor darker(const QColor& c, double f) {
  return QColor(int(c.red() * f), int(c.green() * f), int(c.blue() * f));
}

void load_fonts() {
  for (const char* file : {":/fonts/Barlow-Medium.ttf", ":/fonts/Barlow-SemiBold.ttf", ":/fonts/Barlow-Bold.ttf"})
    QFontDatabase::addApplicationFont(QString::fromLatin1(file));
  // Barlow has Latin only: Japanese, Chinese, Korean and Cyrillic come from the system's fonts (fontconfig), in
  // this order, rather than shipping large fonts.
  QFont::insertSubstitutions(g_regular,
                             {QStringLiteral("Noto Sans CJK JP"), QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Noto Sans CJK KR"),
                              QStringLiteral("Noto Sans"), QStringLiteral("Droid Sans Fallback"), QStringLiteral("DejaVu Sans")});
}
void apply_app_style() {
  const auto& P = pal();
  QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
  QPalette q;
  q.setColor(QPalette::Window, P.shell);
  q.setColor(QPalette::WindowText, P.text);
  q.setColor(QPalette::Base, P.page);
  q.setColor(QPalette::AlternateBase, P.raised);
  q.setColor(QPalette::Text, P.text);
  q.setColor(QPalette::PlaceholderText, P.dim);
  q.setColor(QPalette::Button, P.raised);
  q.setColor(QPalette::ButtonText, P.text);
  q.setColor(QPalette::BrightText, Qt::white);
  q.setColor(QPalette::Highlight, P.accent);
  q.setColor(QPalette::HighlightedText, Qt::white);
  q.setColor(QPalette::ToolTipBase, P.raised);
  q.setColor(QPalette::ToolTipText, P.text);
  q.setColor(QPalette::Link, P.accent);
  q.setColor(QPalette::Light, P.line_strong);
  q.setColor(QPalette::Mid, P.line_strong);
  q.setColor(QPalette::Dark, P.shell);
  q.setColor(QPalette::Shadow, Qt::black);
  for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
    q.setColor(QPalette::Disabled, role, P.dim);
  QApplication::setPalette(q);
}

QFont font_px(double px, int weight) {
  QFont f(g_regular);
  f.setPixelSize(std::max(1, int(px + 0.5)));
  // Barlow Medium stands in for Segoe's regular weight: Barlow's Regular is thinner than Segoe UI on screen.
  f.setWeight(weight == QFont::Normal ? QFont::Medium : QFont::Weight(weight));
  f.setHintingPreference(QFont::PreferVerticalHinting);
  return f;
}
QFont font(Face face) {
  switch (face) {
    case Face::F11: return font_px(11.5, QFont::Normal);
    case Face::F11b: return font_px(11, QFont::DemiBold);
    case Face::F12: return font_px(12, QFont::Normal);
    case Face::F13: return font_px(13, QFont::Normal);
    case Face::F13b: return font_px(13, QFont::DemiBold);
    case Face::F15: return font_px(15, QFont::Normal);
    case Face::F30: return font_px(30, QFont::Normal);
  }
  return font_px(12, QFont::Normal);
}

namespace {
QPainterPath round_path(const QRectF& r, double radius) {
  QPainterPath path;
  const double d = std::min({2 * radius, r.width(), r.height()});
  if (d <= 0) path.addRect(r); else path.addRoundedRect(r, d / 2, d / 2);
  return path;
}
}  // namespace
void fill_box(QPainter& p, double x, double y, double w, double h, double r, const QColor& c) {
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(c);
  p.drawPath(round_path(QRectF(x, y, w, h), r));
  p.restore();
}
void line_box(QPainter& p, double x, double y, double w, double h, double r, const QColor& c) {
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(c, 1.0));
  p.setBrush(Qt::NoBrush);
  p.drawPath(round_path(QRectF(x + 0.5, y + 0.5, w - 1, h - 1), std::max(0.0, r - 0.5)));   // the border inside the rect
  p.restore();
}
void hline(QPainter& p, double x, double y, double w, const QColor& c) {
  p.fillRect(QRectF(x, y, w, 1), c);   // at least one device pixel tall at any scale
}
void dot(QPainter& p, double cx, double cy, double d, const QColor& c) {
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(c);
  p.drawEllipse(QPointF(cx, cy), d / 2, d / 2);
  p.restore();
}
void icon(QPainter& p, Icon id, double x, double y, double px, const QColor& c) {
  if (int(id) < 0 || int(id) >= int(inc::I_COUNT)) return;
  const float* v = inc::kIcons[id];
  const double s = px / 24.0;
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  int i = 0;
  const int subs = int(v[i++]);
  for (int n = 0; n < subs; ++n) {
    const int segs = int(v[i++]);
    path.moveTo(x + v[i] * s, y + v[i + 1] * s);
    i += 2;
    for (int q = 0; q < segs; ++q, i += 6)
      path.cubicTo(x + v[i] * s, y + v[i + 1] * s, x + v[i + 2] * s, y + v[i + 3] * s, x + v[i + 4] * s, y + v[i + 5] * s);
    path.closeSubpath();
  }
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.fillPath(path, c);
  p.restore();
}
QString L10(const QString& english) {
  if (english.isEmpty()) return english;
  const QString whole = QString::fromStdString(core::lang::tx(english.toStdString()));
  if (whole != english) return whole;
  // Core joins some status parts ("Not installed | Off", "hero · 1v1"): each part as Windows translates it.
  for (const QString sep : {QStringLiteral(" | "), QStringLiteral(" · ")})
    if (english.contains(sep)) {
      QStringList parts = english.split(sep);
      for (QString& part : parts) part = L10(part);
      return parts.join(sep);
    }
  return english;
}
QString L10a(const QString& format) {
  QString key = format;
  static const QRegularExpression arg(QStringLiteral("%[1-9]"));
  QStringList order;
  for (auto it = arg.globalMatch(format); it.hasNext();) order << it.next().captured();
  key.replace(arg, QStringLiteral("{}"));
  QString out = L10(key);
  if (out == key) return format;   // no translation: the format as it was
  for (const QString& a : order) {
    const int at = out.indexOf(QStringLiteral("{}"));
    if (at < 0) break;
    out.replace(at, 2, a);
  }
  return out;
}
double text_width(const QFont& f, const QString& s) { return QFontMetricsF(f).horizontalAdvance(L10(s)); }
double tx(QPainter& p, const QString& s0, double x, double y, const QFont& f, const QColor& c, double maxw, Qt::Alignment align) {
  const QString s = L10(s0);
  const QFontMetricsF fm(f);
  const double w = fm.horizontalAdvance(s);
  const QString shown = maxw > 0 ? fm.elidedText(s, Qt::ElideRight, maxw) : s;
  p.save();
  p.setFont(f);
  p.setPen(c);
  p.drawText(QRectF(x, y, maxw > 0 ? maxw : w + 2, fm.height() + 2), int(align | Qt::AlignTop) | Qt::TextSingleLine, shown);
  p.restore();
  return w;
}
void tx_wrap(QPainter& p, const QString& s0, const QRectF& r, const QFont& f, const QColor& c) {
  const QString s = L10(s0);
  p.save();
  p.setFont(f);
  p.setPen(c);
  p.drawText(r, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, s);
  p.restore();
}
const QImage& grain_tile() {
  static const QImage tile = [] {
    QImage im(64, 64, QImage::Format_ARGB32_Premultiplied);
    uint32_t seed = 0x9E3779B9u;
    for (int i = 0; i < 64 * 64; ++i) {
      seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
      const uint32_t a = (seed & 1) ? ((seed >> 8) % 70) * 5 / 100 : 0;
      reinterpret_cast<uint32_t*>(im.bits())[i] = a << 24 | a << 16 | a << 8 | a;   // premultiplied white
    }
    return im;
  }();
  return tile;
}

}  // namespace theme
