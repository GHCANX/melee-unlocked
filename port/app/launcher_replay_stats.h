// The Replays page's rules and the match stats table, as plain functions of launcher::replay::Info: what the
// search and "Hide short games" list, the length sorts, the m:ss clocks, the Overall rows with the better value
// marked, and the cards' port and stage colours. The same rules as launcher_replays.inl (Windows), which keeps its
// own copy for now; the Linux launcher's core and its test use this header (linux-launcher-qt phase 05).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "launcher_replay_data.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

namespace launcher::replay_stats {

// replaysort=0..3 names these.
inline const char* const kSorts[4] = {"Most recent", "Least recent", "Longest game", "Shortest game"};

// A game under 30 seconds. A length not read yet is not short: nothing is hidden on a guess.
inline bool is_short(const launcher::replay::Info& r) { return r.last_frame > -123 && r.last_frame < 30 * 60; }
inline bool length_known(const launcher::replay::Info& r) { return r.last_frame > -123; }
inline int seconds(const launcher::replay::Info& r) { return length_known(r) ? (r.last_frame + 123) / 60 : 0; }

inline std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower((unsigned char)c));
  return s;
}
// The search box's words, lower case. A replay is listed when every word is found in it.
inline std::vector<std::string> search_words(const std::string& text) {
  std::vector<std::string> words;
  std::string word;
  for (char c : text + " ") {
    if (!std::isspace((unsigned char)c)) { word += c; continue; }
    if (!word.empty()) { words.push_back(lower(word)); word.clear(); }
  }
  return words;
}
// What a search looks through: each player's connect code, name and character, the stage, the file name.
inline bool listed(const launcher::replay::Info& r, const std::string& file_name, const std::vector<std::string>& words,
                   bool hide_short) {
  if (hide_short && is_short(r)) return false;
  if (words.empty()) return true;
  std::string text;
  for (const auto& p : r.players) text += p.code + '\n' + p.name + '\n' + launcher::replay::character_name(p.character) + '\n';
  text = lower(text + r.stage + '\n' + file_name);
  for (const auto& w : words)
    if (text.find(w) == std::string::npos) return false;
  return true;
}
// Longest or Shortest game: a length not known goes last either way (use with stable_sort on a newest-first list).
inline bool length_before(int frames_a, int frames_b, bool longest) {
  if ((frames_a > -123) != (frames_b > -123)) return frames_a > -123;
  return longest ? frames_a > frames_b : frames_a < frames_b;
}

inline std::string clock(int frame) {   // m:ss of a frame count (0 = the replay's first frame)
  const int s = std::max(frame, 0) / 60;
  char b[24];
  std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
  return b;
}
inline std::string duration(const launcher::replay::Info& r) {   // "3m 07s", empty when not known
  if (!length_known(r)) return {};
  const int s = seconds(r);
  char b[24];
  std::snprintf(b, sizeof b, "%dm %02ds", s / 60, s % 60);
  return b;
}
inline std::string pct(double v) { return std::to_string(int(std::floor(v + 0.5))) + "%"; }   // half up, as Slippi shows
inline std::string pct_trunc(double v) { return std::to_string(int(v)) + "%"; }
inline std::string num1(double v) { char b[32]; std::snprintf(b, sizeof b, "%.1f", v); return b; }
inline std::string count_of(int part, int whole) {
  return pct(whole ? 100.0 * part / whole : 0.0) + " (" + std::to_string(part) + " / " + std::to_string(whole) + ")";
}
inline std::string count_share(int mine, int theirs) {
  return std::to_string(mine) + " (" + pct(mine + theirs ? 100.0 * mine / (mine + theirs) : 0.0) + ")";
}

// A row of the Overall table: a section heading, or a stat with both players' values; better is 0 or 1 (the value
// shown gold), -1 for none.
struct Row {
  std::string label, value[2];
  int better = -1;
  bool section = false;
};
inline Row stat(const char* label, std::string a, std::string b, double va, double vb, int sense) {
  Row r;
  r.label = label;
  r.value[0] = std::move(a);
  r.value[1] = std::move(b);
  if (sense != 0 && va != vb) r.better = (sense > 0) == (va > vb) ? 0 : 1;
  return r;
}
// The Overall table for a one-on-one match (players[0] and players[1]), as the Windows launcher shows it.
inline std::vector<Row> overall_rows(const launcher::replay::Info& r) {
  using launcher::replay::Player;
  const Player& a = r.players[0];
  const Player& b = r.players[1];
  const double minutes = std::max(1.0, double(r.last_frame + 39)) / 3600.0;   // Slippi's per-minute base
  auto per_kill = [](const Player& p) { return p.kills ? double(p.openings) / p.kills : 0.0; };
  auto per_open = [](const Player& p) { return p.openings ? p.damage_done / p.openings : 0.0; };
  auto conv = [](const Player& p) { return p.openings ? double(p.successful_conversions) / p.openings : 0.0; };
  auto lc = [](const Player& p) { const int t = p.l_success + p.l_fail; return t ? double(p.l_success) / t : 0.0; };
  auto trade = [](const Player& p) { return p.trades ? double(p.beneficial_trades) / p.trades : 0.0; };
  auto slash = [](std::initializer_list<int> v) {
    std::string s;
    for (int n : v) s += (s.empty() ? "" : " / ") + std::to_string(n);
    return s;
  };
  auto rate = [&](const Player& p) {
    char t[64];
    std::snprintf(t, sizeof t, "%.1f%% (%d / %d)", 100 * conv(p), p.successful_conversions, p.openings);
    return std::string(t);
  };
  auto section = [](const char* label) { Row s; s.label = label; s.section = true; return s; };
  std::vector<Row> rows;
  rows.push_back(section("Offense"));
  rows.push_back(stat("Kills", std::to_string(a.kills), std::to_string(b.kills), a.kills, b.kills, 1));
  rows.push_back(stat("Damage Done", num1(a.damage_done), num1(b.damage_done), a.damage_done, b.damage_done, 1));
  rows.push_back(stat("Opening Conversion Rate", rate(a), rate(b), conv(a), conv(b), 1));
  rows.push_back(stat("Openings / Kill", a.kills ? num1(per_kill(a)) : "N/A", b.kills ? num1(per_kill(b)) : "N/A",
                      a.kills ? per_kill(a) : 1e9, b.kills ? per_kill(b) : 1e9, -1));
  rows.push_back(stat("Damage / Opening", num1(per_open(a)), num1(per_open(b)), per_open(a), per_open(b), 1));
  rows.push_back(section("Defense"));
  rows.push_back(stat("Actions (Roll / Air Dodge / Spot Dodge)", slash({a.rolls, a.air_dodges, a.spot_dodges}),
                      slash({b.rolls, b.air_dodges, b.spot_dodges}), 0, 0, 0));
  rows.push_back(section("Neutral"));
  rows.push_back(stat("Neutral Wins", count_share(a.neutral_wins, b.neutral_wins), count_share(b.neutral_wins, a.neutral_wins),
                      a.neutral_wins, b.neutral_wins, 1));
  rows.push_back(stat("Counter Hits", count_share(a.counter_hits, b.counter_hits), count_share(b.counter_hits, a.counter_hits),
                      a.counter_hits, b.counter_hits, 1));
  rows.push_back(stat("Beneficial Trades", std::to_string(a.beneficial_trades) + " (" + pct(100 * trade(a)) + ")",
                      std::to_string(b.beneficial_trades) + " (" + pct(100 * trade(b)) + ")", a.beneficial_trades,
                      b.beneficial_trades, 1));
  rows.push_back(stat("Actions (Wavedash / Waveland / Dash Dance / Ledgegrab)",
                      slash({a.wavedashes, a.wavelands, a.dash_dances, a.ledge_grabs}),
                      slash({b.wavedashes, b.wavelands, b.dash_dances, b.ledge_grabs}), 0, 0, 0));
  rows.push_back(section("General"));
  rows.push_back(stat("Inputs / Minute", num1(a.inputs / minutes), num1(b.inputs / minutes), a.inputs, b.inputs, 1));
  rows.push_back(stat("Digital Inputs / Minute", num1(a.digital_inputs / minutes), num1(b.digital_inputs / minutes),
                      a.digital_inputs, b.digital_inputs, 1));
  rows.push_back(stat("L-Cancel Success Rate", count_of(a.l_success, a.l_success + a.l_fail),
                      count_of(b.l_success, b.l_success + b.l_fail), lc(a), lc(b), 1));
  return rows;
}

// The cards' colours (0xRRGGBB): each port's, and the tint a stage gives its card.
inline uint32_t port_color(int port) {
  static const uint32_t c[4] = {0xE04A5C, 0x4C7CF0, 0xE8B838, 0x44B86A};
  return c[std::clamp(port - 1, 0, 3)];
}
inline uint32_t stage_tint(int stage_id) {
  switch (stage_id) {
    case 0x02: return 0x552C78;
    case 0x03: return 0x2E554A;
    case 0x08: return 0x3A6634;
    case 0x1c: return 0x2A587C;
    case 0x1f: return 0x2C2E70;
    case 0x20: return 0x481E62;
    default: return 0x2A3450;
  }
}

}  // namespace launcher::replay_stats
