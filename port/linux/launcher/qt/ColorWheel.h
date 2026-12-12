// SPDX-License-Identifier: GPL-2.0-or-later
// Launcher color (launcher_theme_picker.inl): an HSV wheel, a brightness bar, a hex code and Apply, 268 by 346, opened
// above the palette tool. The launcher recolours while a colour is picked; Apply keeps it, Esc or a click elsewhere
// puts the old one back.
#pragma once
#include <QRgb>
#include <functional>

class QWidget;
class QPoint;

namespace color_wheel {
// preview: called with each colour picked, and with `start` again when the popup closes without Apply.
// Returns true when Apply kept a colour (the last one previewed).
bool pick(QWidget* parent, const QPoint& at, QRgb start, const std::function<void(QRgb)>& preview);
// The Windows hsv() and to_hsv() (launcher_theme.h): hue in degrees, saturation and value 0 to 1.
QRgb hsv(double h, double s, double v);
void to_hsv(QRgb c, double& h, double& s, double& v);
}  // namespace color_wheel
