// SPDX-License-Identifier: GPL-2.0-or-later
#include "yg_carousel.h"
#include "../runtime/host/stock_icon_cache.h"

#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

using namespace yg_carousel;

static float mid_x(const Card& c) { return (c.corner[0][0] + c.corner[1][0]) / 2; }
static bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

int main() {
  CHECK(!active(0, 0) && active(1, 0) && active(2, 0));   // owner 12-11: the Ring for any friend count
  CHECK(active(3, 0) && active(4, 0) && active(16, 0) && !active(5, 1));
  CHECK(trigger_turns(0, 1, 3, 0) && trigger_turns(1, 1, 3, 0));
  CHECK(!trigger_turns(-1, 1, 3, 0) && !trigger_turns(1, 0, 3, 0) && !trigger_turns(0, 2, 3, 0));
  CHECK(trigger_turns(1, 1, 2, 0) && !trigger_turns(1, 1, 4, 1));
  CHECK(front(0, 0) == -1 && front(1, -12) == 0 && front(2, -1) == 1);

  // Every face is present at rest for the exact three-friend mockup. The side faces are angled, not copies.
  const Card center = project(0, 3, 0, true), right = project(1, 3, 0, true), left = project(2, 3, 0, true);
  CHECK(center.alpha == 1 && left.alpha == 1 && right.alpha == 1);
  CHECK(near(mid_x(center), kCx) && mid_x(left) < kCx - 75 && mid_x(right) > kCx + 75);
  CHECK(near(mid_x(right) + mid_x(left), 2 * kCx));
  CHECK(!near(left.corner[0][1], left.corner[1][1]) && !near(right.corner[0][1], right.corner[1][1]));
  CHECK(hit(3, 0, true, mid_x(left), kCy) == 2 && hit(3, 0, true, mid_x(right), kCy) == 1);
  CHECK(hit(3, 0, true, kCx, kCy) == 0 && hit(3, 0, true, kCx, 91) == 0);
  CHECK(hit(3, 0, true, arrow_x(false), kCy) == kPrev && hit(3, 0, true, arrow_x(true), kCy) == kNext);
  CHECK(hit(3, 0, true, 80, 105) == kNothing);

  // The backside seam changes sides only while virtually transparent, and cannot be clicked there.
  const Card before = project(2, 3, .499f, true), after = project(2, 3, .501f, true);
  CHECK(before.alpha < .001f && after.alpha < .001f);
  CHECK(!contains(before, mid_x(before), kCy) && !contains(after, mid_x(after), kCy));
  CHECK(project(2, 3, .5f, true).alpha == 0);
  CHECK(caption_opacity(0) == 1 && caption_opacity(-.5f) == 0 && caption_opacity(.5f) == 0);
  CHECK(near(caption_opacity(.25f), .5f) && near(caption_opacity(-.25f), .5f));
  CHECK(caption_opacity(.12f) > .8f && caption_opacity(.45f) < .04f);
  for (bool plates : {false, true}) for (int phase = 0; phase < 360; ++phase) {
    for (int i = 0; i < 3; ++i) for (int j = i + 1; j < 3; ++j) {
      const auto a = project(i, 3, phase / 120.0f, plates), b = project(j, 3, phase / 120.0f, plates);
      if (a.alpha < .10f || b.alpha < .10f) continue;
      CHECK(a.corner[1][0] < b.corner[0][0] || b.corner[1][0] < a.corner[0][0]);
    }
  }

  // D-pad and wheel step the same continuous spring. Turning left from zero wraps to the last card.
  Spring ring;
  float spin = 0;
  ring.turn(-1);
  CHECK(ring.advance(spin, 3) && spin < 0 && spin > -0.15f && front(3, spin) == 0);
  for (int t = 0; t < 120; ++t) ring.advance(spin, 3);
  CHECK(near(spin, -1) && front(3, spin) == 2 && near(ring.velocity, 0));
  ring.turn(1); ring.turn(1);
  for (int t = 0; t < 120; ++t) ring.advance(spin, 3);
  CHECK(front(3, spin) == 1 && near(spin, 1));

  // Selecting a side face uses the shortest visible route and never acts on the queued target early.
  ring.snap(0, spin);
  ring.select(2, 3, spin);
  CHECK(near(ring.target, -1) && front(3, spin) == 0);
  for (int t = 0; t < 18; ++t) ring.advance(spin, 3);
  CHECK(front(3, spin) == 2 && hit(3, spin, true, kCx, kCy) == 2);
  for (int cycle = 0; cycle < 100; ++cycle) { ring.turn(1); for (int t = 0; t < 8; ++t) ring.advance(spin, 3); }
  for (int t = 0; t < 120; ++t) ring.advance(spin, 3);
  CHECK(front(3, spin) == 0 && std::fabs(spin) < 24);
  CHECK(!ring.advance(spin, 3));

  // Losing an earlier card while turning changes indices but doesn't jump or kill the spring.
  ring.snap(1, spin);
  ring.turn(1);
  for (int t = 0; t < 4; ++t) ring.advance(spin, 4);
  const float phase = offset(1, 4, spin), velocity = ring.velocity;
  ring.rebase(4, 3, 1, 0, 1, spin);
  CHECK(near(offset(0, 3, spin), phase) && near(ring.velocity, velocity) && near(ring.target, 1));
  for (int t = 0; t < 120; ++t) ring.advance(spin, 3);
  CHECK(front(3, spin) == 1);
  ring.snap(0, spin);
  ring.turn(-1);
  for (int t = 0; t < 4; ++t) ring.advance(spin, 3);
  const float left_phase = offset(0, 3, spin), left_velocity = ring.velocity;
  ring.rebase(3, 4, 0, 0, 2, spin);
  CHECK(near(offset(0, 4, spin), left_phase) && near(ring.velocity, left_velocity) && near(ring.target, -2));
  ring.rebase(4, 2, 0, 0, -1, spin);
  CHECK(near(spin, 0) && near(ring.target, 0) && near(ring.velocity, 0));

  // A disc that isn't ready on first paint can load stock icons on a later draw.
  using host::stock_icon_cache::Retry;
  Retry bowser, fox;
  const Retry::Clock::time_point now{};
  CHECK(bowser.try_now(now));
  CHECK(!bowser.try_now(now + std::chrono::milliseconds(999)));
  CHECK(fox.try_now(now + std::chrono::milliseconds(1)));
  CHECK(bowser.try_now(now + std::chrono::seconds(1)));
  CHECK(!bowser.try_now(now + std::chrono::milliseconds(1001)));
  std::puts("yougame friends carousel: projection, seam, caption, pointer, spring, live roster and stock retry passed");
  return 0;
}
