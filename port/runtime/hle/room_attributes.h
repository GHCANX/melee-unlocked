// Player-facing labels for an advertised Friends room's opt-in permissions.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../abi/mu_movement_assists.h"
#include <string>
#include <vector>

namespace room_attributes {
inline bool known(int flags) {
  return flags >= 0 && flags <= MU_ROOM_RULE_FLAGS && (flags & MU_ROOM_PERSONAL);
}

inline std::vector<std::string> labels(int flags) {
  if (!known(flags)) return {};
  std::vector<std::string> out;
  if (flags & MU_ROOM_ALLOW_20XX) out.push_back("20XX 1.03 allowed");
  out.push_back(flags & MU_ROOM_DENY_TAP ? "Tap jump required" : "Tap jump off allowed");
  out.push_back(flags & MU_ROOM_DENY_TILT ? "Smash stick only" : "Tilt stick allowed");
  if (flags & MU_ASSIST_WAVEDASH) out.push_back("Wavedash Assist allowed");
  if (flags & MU_ASSIST_BUFFER) out.push_back("Input buffer allowed");
  if (flags & MU_ASSIST_WALLJUMP) out.push_back("Rivals wall jump allowed");
  return out;
}
}  // namespace room_attributes
