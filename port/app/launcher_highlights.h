// Highlights: the moments of a replay worth watching again (combos, kills, zero-to-deaths), found in the punishes
// and stocks launcher_replay_stats.inl already computes for the stats view, and the Replays page's Highlights filters
// and sorts over them. Plain functions of launcher::replay::Info, so the launchers and the tests share them.
// The filter vocabulary follows Lunar Clipper's (github.com/madenney/lm-clipper); no code of it is used here.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "launcher_replay_data.h"
#include "launcher_replay_stats.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace launcher::highlights {

enum class Kind { Combo = 0, Kill = 1, ZeroToDeath = 2, Edgeguard = 3 };   // the most specific one: a zero-to-death or edgeguard is also a kill

// A zero-to-death: a punish that took a stock from under this percent.
constexpr float kZeroToDeathPercent = 10.f;
// The shortest punish listed at all, in hits (a single hit is listed only when it took a stock).
constexpr int kMinHitsListed = 2;
// Slippi frame numbering: frame 0 of Conversion/Highlight is Slippi frame -123.
constexpr int kSlippiFirstFrame = -123;
// Lead-in and follow-through around a highlight when watching or exporting a clip (at 60 fps).
constexpr int kClipPreRoll = 120;    // 2 seconds before the opening hit
constexpr int kClipPostRoll = 90;    // 1.5 seconds after the conversion ends
constexpr int kClipFallbackLen = 300; // 5 seconds when end_frame is open (-1)

struct Highlight {
  Kind kind = Kind::Combo;
  int attacker = 0, victim = 1;            // indexes into Info::players
  int start_frame = 0, end_frame = -1;     // Conversion's frames (0 = the replay's first frame), end -1: still going
  float start_percent = 0, end_percent = 0;
  int hits = 0;
  bool killed = false;
  int last_move = -1;                      // Slippi move id (launcher::replay::move_name)
  int direction = -1;                      // the victim's blast zone for a kill: 0 down, 1 left, 2 right, 3 up
  int score = 0;                           // Best first: higher is better

  float damage() const { return std::max(0.f, end_percent - start_percent); }
};

inline int score(const Highlight& h) {
  int s = h.hits * 8 + int(std::lround(h.damage()));
  if (h.killed) s += 30;
  if (h.kind == Kind::ZeroToDeath) s += 50;
  else if (h.kind == Kind::Edgeguard) s += 25;
  if (h.killed && h.direction == 0) s += 10;   // off the bottom: a spike or a meteor more often than not
  return s;
}

// Every highlight of a two-player game, earliest first. Needs the stats (inspect(path, true)): none without them.
inline std::vector<Highlight> find(const launcher::replay::Info& info) {
  std::vector<Highlight> out;
  if (!info.stats_loaded || info.players.size() != 2) return out;
  for (int a = 0; a < 2; ++a) {
    const auto& victim = info.players[size_t(1 - a)];
    for (const auto& c : info.players[size_t(a)].conversions) {
      if (c.moves < (c.killed ? 1 : kMinHitsListed)) continue;
      Highlight h;
      h.attacker = a;
      h.victim = 1 - a;
      h.start_frame = c.start_frame;
      h.end_frame = c.end_frame;
      h.start_percent = c.start_percent;
      h.end_percent = c.end_percent;
      h.hits = c.moves;
      h.killed = c.killed;
      h.last_move = c.last_move;
      if (c.killed) {
        for (const auto& s : victim.stock_list)
          if (s.direction >= 0 && s.end_frame == c.end_frame) { h.direction = s.direction; break; }
        h.kind = c.start_percent < kZeroToDeathPercent ? Kind::ZeroToDeath
               : c.edgeguard ? Kind::Edgeguard : Kind::Kill;
      }
      h.score = score(h);
      out.push_back(h);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const Highlight& x, const Highlight& y) { return x.start_frame < y.start_frame; });
  return out;
}

// What the Highlights view lists: a highlight is kept when one of its ticked kinds says so and it has the hits.
struct Filter {
  bool combos = true, kills = true, zero_to_deaths = true, edgeguards = true;
  int min_hits = 3;
  std::string code;   // only highlights this connect code made (any case); empty = anyone's
};
inline bool kind_wanted(const Highlight& h, const Filter& f) {
  if (h.kind == Kind::ZeroToDeath && f.zero_to_deaths) return true;
  if (h.kind == Kind::Edgeguard && f.edgeguards) return true;
  if (h.killed) return f.kills;
  return f.combos;
}
inline bool keep(const Highlight& h, const launcher::replay::Info& info, const Filter& f) {
  if (!kind_wanted(h, f) || h.hits < f.min_hits) return false;
  if (!f.code.empty()) {
    if (h.attacker < 0 || size_t(h.attacker) >= info.players.size()) return false;
    if (launcher::replay_stats::lower(info.players[size_t(h.attacker)].code) != launcher::replay_stats::lower(f.code)) return false;
  }
  return true;
}

// hlsort=0..3 names these.
inline const char* const kSorts[4] = {"Best first", "Most recent", "Most hits", "Most damage"};
enum class Sort { Best = 0, Recent = 1, Hits = 2, Damage = 3 };
// Before: the order of two highlights (recent: the list's own order, so a stable sort keeps it).
inline bool before(const Highlight& a, const Highlight& b, Sort s) {
  switch (s) {
    case Sort::Best: return a.score > b.score;
    case Sort::Hits: return a.hits != b.hits ? a.hits > b.hits : a.damage() > b.damage();
    case Sort::Damage: return a.damage() != b.damage() ? a.damage() > b.damage() : a.hits > b.hits;
    default: return false;
  }
}

inline const char* kind_name(Kind k) {
  return k == Kind::ZeroToDeath ? "Zero-to-death" : k == Kind::Edgeguard ? "Edgeguard" : k == Kind::Kill ? "Kill" : "Combo";
}
inline const char* kind_slug(Kind k) {
  return k == Kind::ZeroToDeath ? "ztd" : k == Kind::Edgeguard ? "edgeguard" : k == Kind::Kill ? "kill" : "combo";
}
inline const char* direction_name(int d) {
  return d == 0 ? "off the bottom" : d == 1 ? "off the left" : d == 2 ? "off the right" : d == 3 ? "off the top" : "";
}
// The card's line: "Kill · 4 hits · 38% to KO · Forward Smash, off the top", "Combo · 6 hits · 12% to 71%".
inline std::string describe(const Highlight& h) {
  namespace rs = launcher::replay_stats;
  const std::string dot = " \xC2\xB7 ";
  std::string s = std::string(kind_name(h.kind)) + dot + std::to_string(h.hits) + (h.hits == 1 ? " hit" : " hits") + dot +
                  rs::pct_trunc(h.start_percent) + " to " + (h.killed ? std::string("KO") : rs::pct_trunc(h.end_percent));
  if (h.killed) {
    std::string end = h.last_move >= 0 ? launcher::replay::move_name(h.last_move) : "";
    const std::string dir = direction_name(h.direction);
    if (!dir.empty()) end += (end.empty() ? "" : ", ") + dir;
    if (!end.empty()) s += dot + end;
  }
  return s;
}
// The m:ss into the replay where it starts.
inline std::string at(const Highlight& h) { return launcher::replay_stats::clock(h.start_frame); }
// Slippi frame numbers (first frame is -123) for watching from the moment and exporting a clip.
inline int watch_start_frame(const Highlight& h) {
  return std::max(kSlippiFirstFrame, h.start_frame + kSlippiFirstFrame - kClipPreRoll);
}
inline int clip_start_frame(const Highlight& h) { return watch_start_frame(h); }
inline int clip_end_frame(const Highlight& h) {
  const int end = h.end_frame >= h.start_frame ? h.end_frame : h.start_frame + kClipFallbackLen;
  return end + kSlippiFirstFrame + kClipPostRoll;
}
// Output file stem for an exported highlight clip: "<replay>_0m16s_kill".
inline std::string clip_stem(const std::string& file_stem, const Highlight& h) {
  const int sec = std::max(0, h.start_frame) / 60;
  char stamp[32];
  std::snprintf(stamp, sizeof stamp, "_%dm%02ds_%s", sec / 60, sec % 60, kind_slug(h.kind));
  return file_stem + stamp;
}

}  // namespace launcher::highlights
