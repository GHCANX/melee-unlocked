// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "launcher_room_directory.h"
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace launcher::watch_directory {
struct Match { std::string room, name, mode; };
struct Listing { bool valid = false; std::vector<Match> matches; };
inline Listing parse(const std::string& body) {
  using nlohmann::json;
  Listing list;
  const auto data = json::parse(body, nullptr, false);
  if (!data.is_object() || !data.count("matches") || !data["matches"].is_array()) return list;
  list.valid = true;
  const auto str = [](const json& object, const char* field) {
    return object.count(field) && object[field].is_string() ? object[field].get<std::string>() : std::string();
  };
  std::set<std::string> rooms;
  for (const auto& item : data["matches"]) {
    if (list.matches.size() >= 20) break;
    if (!item.is_object() || !item.count("friend") || !item["friend"].is_object()) continue;
    auto room = str(item, "room");
    if (!launcher::room_directory::valid_code(room)) continue;
    auto name = str(item["friend"], "name");
    if (name.empty()) name = str(item["friend"], "username");
    if (name.empty() || !rooms.insert(room).second) continue;
    const auto mode = str(item, "mode");
    list.matches.push_back({std::move(room), std::move(name), mode == "squad" ? "Squad Strike" :
                            mode == "teams" || mode == "doubles" ? "Teams" : "Friends match"});
  }
  return list;
}
}  // namespace launcher::watch_directory
