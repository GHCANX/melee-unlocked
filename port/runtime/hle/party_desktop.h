// Same-user bridge. The game remains the only participant in its Friends room.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "chat_wire.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace chat::desktop_party {
namespace fs = std::filesystem;
using json = nlohmann::json;
constexpr auto kState = "party-now.json";
constexpr auto kSend = "party-send.json";
constexpr int kMaxLines = 40;

inline std::string field(const json& object, const char* key) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

inline bool session_id(const std::string& session) {
  if (session.size() != 32) return false;
  for (unsigned char c : session)
    if (!(c >= 'a' && c <= 'f') && !(c >= '0' && c <= '9')) return false;
  return true;
}

inline json read(const fs::path& path, std::size_t limit, int ttl) {
  std::error_code ec;
  const auto length = fs::file_size(path, ec);
  if (ec || length == 0 || length > limit) return {};
  const auto stamp = fs::last_write_time(path, ec);
  const auto now = fs::file_time_type::clock::now();
  if (ec || stamp > now + std::chrono::seconds(1) || now - stamp >= std::chrono::seconds(ttl)) return {};
  std::ifstream in(path, std::ios::binary);
  std::string data(static_cast<std::size_t>(length), '\0');
  if (!in.read(data.data(), static_cast<std::streamsize>(length)) || in.peek() != std::char_traits<char>::eof()) return {};
  return json::parse(data, nullptr, false);
}

inline bool publish(const fs::path& path, const json& value, bool replace) {
  fs::path temp = path;
  temp += ".tmp";
  const std::string bytes = value.dump(-1, ' ', false, json::error_handler_t::replace);
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) return false;
  }
  std::error_code ec;
#ifdef _WIN32
  const bool ok = MoveFileExW(temp.c_str(), path.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0) != 0;
#else
  if (replace) fs::rename(temp, path, ec);
  else fs::create_hard_link(temp, path, ec);
  const bool ok = !ec;
#endif
  fs::remove(temp, ec);
  return ok;
}

inline std::string take(const fs::path& directory, const std::string& session) {
  const auto pending = directory / kSend;
  auto claimed = pending;
  claimed += ".taken";
  std::error_code ec;
  fs::remove(claimed, ec);
  fs::rename(pending, claimed, ec);
  if (ec) return {};
  const auto message = read(claimed, 4096, 3);
  fs::remove(claimed, ec);
  if (!session_id(session) || field(message, "session") != session) return {};
  const auto body = field(message, "body");
  if (body.empty() || body.size() > 480 || wire::sanitize(body) != body) return {};
  return body;
}
}  // namespace chat::desktop_party
