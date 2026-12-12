// Shared C2 ring projection, spring and hit geometry. All positions are in the 492 x 116 overlay.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

namespace yg_carousel {
constexpr float kWidth = 492, kHeight = 116, kTop = 39;
constexpr float kCx = 246, kCy = 37;

// Owner 12-11 ("match my gif mockup": two friends showed as two flat faces): the Ring for any friend count, never
// duplicated cards; one friend is its front card alone.
inline bool active(int count, int layout) { return layout == 0 && count >= 1; }
inline bool trigger_turns(int tab, int area, int count, int layout) { return tab >= 0 && area == 1 && active(count, layout); }
inline int wrap(int i, int count) { return count > 0 ? ((i % count) + count) % count : -1; }
inline int front(int count, float spin) { return wrap((int)std::floor(spin + 0.5f), count); }
inline float offset(int index, int count, float spin) {
  const float n = (float)count;
  float d = std::fmod((float)index - spin, n);
  if (d < -n / 2) d += n;
  if (d >= n / 2) d -= n;
  return d;
}

inline float caption_opacity(float face_offset) {
  const float t = std::clamp(1 - 2 * std::fabs(face_offset), 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

struct Card {
  float off = 0, alpha = 0, shade = 1;
  float corner[4][2]{};
};

inline Card project(int index, int count, float spin, bool plates) {
  Card card;
  if (count < 3 || index < 0 || index >= count) return card;
  const float d = card.off = offset(index, count, spin);
  const float end = std::min(2.6f, count / 2.0f), dist = std::fabs(d);
  // When moving around the back of a short ring, fade to zero before wrapping its screen side.
  // Each friend is projected once, so there is never a mirrored duplicate, even on a three-friend ring.
  if (dist >= end) return card;
  const float t = std::clamp((end - dist) / 0.42f, 0.0f, 1.0f);
  card.alpha = t * t * (3 - 2 * t);
  constexpr float kStep = 33 * 3.14159265f / 180, kRadius = 192, kFocal = 460;
  const float theta = d * kStep, c = std::cos(theta), s = std::sin(theta);
  card.shade = std::max(0.25f, 0.45f + 0.55f * c);
  const float hx = plates ? 35 : 33, hy = plates ? 32 : 33;
  const float local[4][2] = {{-hx, -hy}, {hx, -hy}, {hx, hy}, {-hx, hy}};
  for (int q = 0; q < 4; ++q) {
    const float x = kRadius * s + local[q][0] * c;
    const float z = kRadius * (c - 1) - local[q][0] * s;
    const float perspective = kFocal / (kFocal - z);
    card.corner[q][0] = kCx + x * perspective;
    card.corner[q][1] = kCy + local[q][1] * perspective;
  }
  if (card.corner[0][0] >= card.corner[1][0]) card.alpha = 0;  // back faces never show mirrored portraits
  return card;
}

inline bool contains(const Card& card, float x, float y) {
  if (card.alpha < 0.20f) return false;
  for (int i = 0; i < 4; ++i) {
    const float* a = card.corner[i]; const float* b = card.corner[(i + 1) % 4];
    if ((b[0] - a[0]) * (y - a[1]) < (b[1] - a[1]) * (x - a[0])) return false;
  }
  return true;
}

constexpr int kNothing = -1, kPrev = -2, kNext = -3;
constexpr float arrow_x(bool right) { return right ? 470.0f : 14.0f; }
inline int hit(int count, float spin, bool plates, float x, float y) {
  if (y < 0 || y >= kHeight) return kNothing;
  if (std::fabs(y - kCy) <= 14) {
    if (x >= arrow_x(false) - 8 && x <= arrow_x(false) + 18) return kPrev;
    if (x >= arrow_x(true) - 8 && x <= arrow_x(true) + 18) return kNext;
  }
  int picked = kNothing;
  float nearest = 3;
  for (int i = 0; i < count; ++i) {
    const Card card = project(i, count, spin, plates);
    if (contains(card, x, y) && std::fabs(card.off) < nearest) {
      nearest = std::fabs(card.off); picked = i;
    }
  }
  if (picked == kNothing && y >= 74 && std::fabs(x - kCx) < 120) return front(count, spin);
  return picked;
}

struct Spring {
  float target = 0, velocity = 0;

  void select(int index, int count, float spin) { target = std::round(spin + offset(index, count, spin)); }
  void snap(float index, float& spin) { spin = target = index; velocity = 0; }
  void turn(int steps) { target += steps; }
  void rebase(int old_count, int new_count, int old_front, int new_front, int new_target, float& spin) {
    if (new_front < 0 || old_count < 3 || new_count < 3 || new_target < 0) {
      snap((float)std::max(0, new_front >= 0 ? new_front : new_target), spin);
      return;
    }
    const float old_remaining = target - spin;
    spin = new_front - offset(old_front, old_count, spin);
    // There can be two paths to the same portrait. Keep the direction already in flight.
    target = std::round(spin + offset(new_target, new_count, spin + old_remaining) + old_remaining);
  }
  bool advance(float& spin, int count) {
    if (std::fabs(target - spin) <= 0.002f && std::fabs(velocity) <= 0.002f) {
      if (target == spin && velocity == 0) return false;
      snap(target, spin);
    } else {
      // Analytic critically damped spring at 60 Hz, no step-size overshoot for a quick reversal.
      constexpr float w = 14, dt = 1.0f / 60.0f;
      const float error = spin - target, beat = (velocity + w * error) * dt, decay = std::exp(-w * dt);
      spin = target + (error + beat) * decay;
      velocity = (velocity - w * beat) * decay;
    }
    // A long-held stick shouldn't keep increasing the precision needed for an equivalent rotation.
    if (count > 0 && std::fabs(target) > count * 8.0f) {
      const float lap = std::trunc(target / count) * count;
      target -= lap; spin -= lap;
    }
    return true;
  }
};
}  // namespace yg_carousel
