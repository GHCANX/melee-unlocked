// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <nlohmann/json.hpp>
#include <string>

namespace launcher::friend_reply {
using nlohmann::json;
enum Link { None, Friends, Requested, Incoming };
inline Link link(const std::string& value) {
  if (value == "friends") return Friends;
  if (value == "requested") return Requested;
  if (value == "incoming") return Incoming;
  return None;
}
struct Result { bool ok; std::string message; };
inline std::string detail(const json& reply) {
  if (!reply.is_object()) return {};
  for (auto key : {"message", "error"}) {
    const auto item = reply.find(key);
    if (item != reply.end() && item->is_string() && !item->get_ref<const std::string&>().empty())
      return item->get<std::string>().substr(0, 240);
  }
  return {};
}
inline bool declined(const json& reply) {
  if (reply.is_boolean()) return !reply.get<bool>();
  if (!reply.is_object()) return false;
  for (auto key : {"ok", "success"}) {
    const auto item = reply.find(key);
    if (item != reply.end() && item->is_boolean() && !item->get<bool>()) return true;
  }
  const auto error = reply.find("error");
  return error != reply.end() && !error->is_null() &&
      (error->is_string() ? !error->get_ref<const std::string&>().empty() : !error->empty());
}
inline Result interpret(int status, const std::string& body, bool accept) {
  const json reply = json::parse(body, nullptr, false);
  if (status == 401) return {false, "YouGame wants you to sign in again."};
  if (status == 429) return {false, "Too many friend requests. Wait a moment and try again."};
  if (status >= 200 && status < 300 && !declined(reply) && (body.empty() || !reply.is_discarded()))
    return {true, accept ? "You're friends now." : "Friend request sent."};
  const auto why = detail(reply);
  return {false, why.empty() ? "YouGame did not confirm the friend request. Try again from Friends." : "YouGame: " + why};
}
} // namespace launcher::friend_reply
