// "Opponents' stages": which custom stages from other players the game loads. One choice, shared by the Windows and
// Linux launchers (launcher.ini sbdownloads=), passed to each game they start in two variables. The player's own stage
// files are not affected by it.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>

namespace launcher::custom_stages {
constexpr int kOff = 0;       // none (the default: no line in launcher.ini, or a value this build does not know)
constexpr int kMatches = 1;   // the opponents' in online matches
constexpr int kReplays = 2;   // and the one a replay or broadcast carries

// The owner did not know what a button reading "Matches" was (12-27): the words say what it does.
constexpr const char* kTitle = "Opponents' stages";
constexpr int kMenu[] = {kMatches, kReplays, kOff};   // the order the menu lists them in

inline int valid(int choice) { return choice >= kOff && choice <= kReplays ? choice : kOff; }
// In the menu.
inline const char* option(int choice) {
  return choice == kOff ? "Off" : choice == kReplays ? "On in matches and replays" : "On in matches";
}
// On the button, after its name.
inline const char* value(int choice) {
  return choice == kOff ? "Off" : choice == kReplays ? "On + replays" : "On";
}
// Said when it changes. The game reads it when it starts.
inline const char* changed(int choice, bool playing) {
  return playing              ? "Custom stages: applies from the next game start."
         : choice == kOff     ? "Custom stages from other players are off."
         : choice == kReplays ? "Custom stages load in online matches, and from replays and broadcasts you watch."
                              : "Custom stages load in online matches, not from replays or broadcasts.";
}

// launcher.ini. An older launcher wrote sbdownloads=1 for on and no line for off, so no line has to stay off.
inline bool read_ini(const std::string& line, int& choice) {
  if (line.size() != 13 || line.compare(0, 12, "sbdownloads=") != 0) return false;
  choice = valid(line[12] - '0');
  return true;
}
inline std::string ini_line(int choice) { return "sbdownloads=" + std::to_string(valid(choice)); }

// The game's variables: "1", or not set (never inherited). sb_stage_wire.h downloads_on reads both.
constexpr const char* kMatchEnv = "MELEE_SB_DOWNLOADS";
constexpr const char* kReplayEnv = "MELEE_SB_REPLAYS";
inline bool matches(int choice) { return choice != kOff; }
inline bool replays(int choice) { return choice == kReplays; }
}  // namespace launcher::custom_stages
