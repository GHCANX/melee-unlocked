// SPDX-License-Identifier: GPL-2.0-or-later
#include "ColorWheel.h"
#include "Theme.h"

#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

#include <algorithm>
#include <cmath>

using theme::L10;

namespace color_wheel {

QRgb hsv(double hue, double saturation, double value) {
  hue = std::fmod(hue + 360.0, 360.0);
  saturation = std::clamp(saturation, 0.0, 1.0);
  value = std::clamp(value, 0.0, 1.0);
  const double c = value * saturation, x = c * (1 - std::abs(std::fmod(hue / 60.0, 2.0) - 1)), m = value - c;
  double r = 0, g = 0, b = 0;
  if (hue < 60) { r = c; g = x; } else if (hue < 120) { r = x; g = c; } else if (hue < 180) { g = c; b = x; }
  else if (hue < 240) { g = x; b = c; } else if (hue < 300) { r = x; b = c; } else { r = c; b = x; }
  return qRgb(int((r + m) * 255 + .5), int((g + m) * 255 + .5), int((b + m) * 255 + .5));
}

void to_hsv(QRgb c, double& hue, double& saturation, double& value) {
  const double r = qRed(c) / 255.0, g = qGreen(c) / 255.0, b = qBlue(c) / 255.0;
  const double hi = std::max({r, g, b}), lo = std::min({r, g, b}), delta = hi - lo;
  value = hi; saturation = hi == 0 ? 0 : delta / hi; hue = 0;
  if (delta > 0) {
    if (hi == r) hue = 60 * std::fmod((g - b) / delta + 6, 6.0);
    else if (hi == g) hue = 60 * ((b - r) / delta + 2);
    else hue = 60 * ((r - g) / delta + 4);
  }
}

namespace {
constexpr int W = 268, H = 314, CX = 134, CY = 156, RADIUS = 78;   // Windows' 346 less the Classic-only Background row

QColor on_accent(QRgb a) {   // launcher_theme.h on_accent
  const double lum = .2126 * qRed(a) + .7152 * qGreen(a) + .0722 * qBlue(a);
  return lum > 169 ? QColor(16, 23, 38) : QColor(Qt::white);
}

class Picker : public QDialog {
 public:
  Picker(QWidget* parent, QRgb start, const std::function<void(QRgb)>& preview)
      : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint), preview_(preview), color_(start) {
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(W, H);
    setAccessibleName(L10(QStringLiteral("Launcher color")));
    to_hsv(start, h_, s_, v_);
    hex_ = new QLineEdit(this);
    hex_->setGeometry(30, 277, 85, 20);
    hex_->setFrame(false);
    hex_->setMaxLength(7);
    hex_->setFont(theme::font_px(13, QFont::Normal));
    hex_->setAccessibleName(L10(QStringLiteral("Pick a color or enter a hex code")));
    const auto& P = theme::pal();
    hex_->setStyleSheet(QStringLiteral("QLineEdit { background: %1; color: %2; border: none; }").arg(P.page.name(), P.text.name()));
    connect(hex_, &QLineEdit::returnPressed, this, [this] { apply(); });
    connect(hex_, &QLineEdit::textEdited, this, [this](const QString&) {
      QRgb c;
      if (parse(&c)) { color_ = c; to_hsv(c, h_, s_, v_); preview_(c); update(); }
    });
    show_hex();
    wheel_ = make_wheel();
  }
  bool applied() const { return applied_; }

 protected:
  void paintEvent(QPaintEvent*) override {
    const auto& P = theme::pal();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(P.line_strong, 1));
    p.setBrush(P.raised);
    p.drawRoundedRect(QRectF(1.5, 1.5, W - 3, H - 3), 12, 12);
    p.setPen(P.text);
    p.setFont(theme::font_px(15, QFont::DemiBold));
    p.drawText(QRectF(20, 15, 228, 24), Qt::AlignLeft | Qt::AlignVCenter, L10(QStringLiteral("Launcher color")));
    p.setPen(P.dim);
    p.setFont(theme::font_px(12, QFont::Normal));
    p.drawText(QRectF(20, 42, 232, 20), Qt::AlignLeft | Qt::AlignVCenter, L10(QStringLiteral("Pick a color or enter a hex code")));
    p.drawImage(CX - RADIUS, CY - RADIUS, wheel_);
    const double rad = h_ * M_PI / 180.0;
    const QPointF dot(CX + std::cos(rad) * s_ * RADIUS, CY - std::sin(rad) * s_ * RADIUS);
    p.setPen(QPen(QColor(22, 27, 42), 1.5));
    p.setBrush(Qt::white);
    p.drawEllipse(dot, 6, 6);
    p.setRenderHint(QPainter::Antialiasing, false);
    for (int x = 44; x < 224; ++x) p.fillRect(QRect(x, 246, 1, 15), QColor(hsv(h_, s_, (x - 44) / 180.0)));
    p.fillRect(QRect(44 + int(v_ * 180) - 2, 243, 4, 21), P.text);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(P.line_strong, 1));
    p.setBrush(P.page);
    p.drawRoundedRect(QRectF(20.5, 272.5, 105, 30), 6, 6);
    QLinearGradient g(0, 268, 0, 303);
    g.setColorAt(0, QColor(color_).lighter(112));
    g.setColorAt(1, QColor(color_));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(QRectF(137, 268, 109, 35), 7, 7);
    p.setPen(on_accent(color_));
    p.setFont(theme::font_px(14, QFont::DemiBold));
    p.drawText(QRectF(137, 268, 109, 35), Qt::AlignCenter, L10(QStringLiteral("Apply")));
  }
  void mousePressEvent(QMouseEvent* e) override {
    const QPointF m = e->position();
    if (!rect().contains(m.toPoint())) { reject(); return; }   // a click outside the popup
    if (QRectF(137, 268, 109, 35).contains(m)) { apply(); return; }
    drag_ = pick_at(m);
  }
  void mouseMoveEvent(QMouseEvent* e) override {
    if (drag_) pick_at(e->position(), true);
  }
  void mouseReleaseEvent(QMouseEvent*) override { drag_ = false; }
  void keyPressEvent(QKeyEvent* e) override {
    if (e->key() == Qt::Key_Escape) { reject(); return; }
    QDialog::keyPressEvent(e);
  }

 private:
  QImage make_wheel() const {
    const int side = RADIUS * 2 + 1;
    QImage im(side, side, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < side; ++y) {
      auto* row = reinterpret_cast<QRgb*>(im.scanLine(y));
      for (int x = 0; x < side; ++x) {
        const double dx = x - RADIUS, dy = RADIUS - y, dist = std::sqrt(dx * dx + dy * dy);
        const int alpha = int(std::clamp(RADIUS + .5 - dist, 0.0, 1.0) * 255 + .5);
        if (!alpha) { row[x] = 0; continue; }
        const double hue = std::fmod(std::atan2(dy, dx) * 180 / M_PI + 360, 360.0);
        const QRgb c = hsv(hue, dist / RADIUS, 1);
        row[x] = qPremultiply(qRgba(qRed(c), qGreen(c), qBlue(c), alpha));
      }
    }
    return im;
  }
  bool pick_at(const QPointF& m, bool dragging = false) {
    const double dx = m.x() - CX, dy = CY - m.y(), dist = std::sqrt(dx * dx + dy * dy);
    if ((dist <= RADIUS + 2 && dist >= 3) || (dragging && !bar_)) {
      bar_ = false;
      h_ = std::fmod(std::atan2(dy, dx) * 180 / M_PI + 360, 360.0);
      s_ = std::clamp(dist / RADIUS, 0.0, 1.0);
    } else if ((m.y() >= 243 && m.y() <= 264 && m.x() >= 40 && m.x() <= 228) || (dragging && bar_)) {
      bar_ = true;
      v_ = std::clamp((m.x() - 44) / 180.0, 0.0, 1.0);
    } else {
      return false;
    }
    color_ = hsv(h_, s_, v_);
    show_hex();
    preview_(color_);
    update();
    return true;
  }
  void show_hex() {
    hex_->setText(QStringLiteral("#%1").arg(color_ & 0xFFFFFF, 6, 16, QLatin1Char('0')).toUpper());
  }
  bool parse(QRgb* out) const {
    QString t = hex_->text().trimmed();
    if (t.startsWith(QLatin1Char('#'))) t.remove(0, 1);
    if (t.size() != 6) return false;
    bool ok = false;
    const uint v = t.toUInt(&ok, 16);
    if (!ok) return false;
    *out = qRgb((v >> 16) & 255, (v >> 8) & 255, v & 255);
    return true;
  }
  void apply() {
    QRgb c;
    if (!parse(&c)) { QApplication::beep(); hex_->setFocus(); hex_->selectAll(); return; }
    color_ = c;
    preview_(c);
    applied_ = true;
    accept();
  }

  std::function<void(QRgb)> preview_;
  QRgb color_;
  double h_ = 268, s_ = .65, v_ = .93;
  QLineEdit* hex_ = nullptr;
  QImage wheel_;
  bool drag_ = false, bar_ = false, applied_ = false;
};
}  // namespace

bool pick(QWidget* parent, const QPoint& at, QRgb start, const std::function<void(QRgb)>& preview) {
  Picker d(parent, start, preview);
  QRect r(at - QPoint(0, H + 8), QSize(W, H));   // above the palette tool, as on Windows
  if (const QScreen* s = QApplication::screenAt(at)) {
    const QRect a = s->availableGeometry();
    r.moveLeft(std::clamp(r.left(), a.left(), a.right() - W));
    r.moveTop(std::clamp(r.top(), a.top(), a.bottom() - H));
  }
  d.move(r.topLeft());
  d.exec();
  if (!d.applied()) preview(start);
  return d.applied();
}

}  // namespace color_wheel
