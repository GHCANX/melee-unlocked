// Re-tint the measured reference colors without changing their lightness ladder.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

namespace room_theme {
constexpr int kReference = 0x6C5FC0;
struct Hsl { double h, s, l; };
inline Hsl unpack(int color) {
  const double r = ((color >> 16) & 255) / 255.0, g = ((color >> 8) & 255) / 255.0, b = (color & 255) / 255.0;
  const double lo = std::min({r, g, b}), hi = std::max({r, g, b}), d = hi - lo;
  const double l = (hi + lo) / 2;
  if (d == 0) return {0, 0, l};
  const double h = hi == r ? (g - b) / d : hi == g ? (b - r) / d + 2 : (r - g) / d + 4;
  return {h, d / (1 - std::abs(2 * l - 1)), l};
}
inline int tint(int sample, int selected) {
  if (selected < 0 || selected > 0xFFFFFF || selected == kReference) return sample;
  auto old = unpack(sample);
  const auto base = unpack(kReference), next = unpack(selected);
  if (old.s == 0) return sample;
  double h = std::fmod(old.h + next.h - base.h + 12, 6);
  const double sat = std::clamp(old.s * next.s / base.s, 0.0, 1.0);
  const double c = (1 - std::abs(2 * old.l - 1)) * sat, x = c * (1 - std::abs(std::fmod(h, 2) - 1));
  const double m = old.l - c / 2;
  const auto channel = [&](double n) { return (int)std::lround(255 * std::clamp(n + m, 0.0, 1.0)); };
  const double r = h < 1 || h >= 5 ? c : h < 2 || h >= 4 ? x : 0;
  const double g = h >= 1 && h < 3 ? c : h < 1 || h < 4 ? x : 0;
  const double b = h >= 3 && h < 5 ? c : h >= 2 && (h < 3 || h >= 5) ? x : 0;
  return (channel(r) << 16) | (channel(g) << 8) | channel(b);
}
}  // namespace room_theme
