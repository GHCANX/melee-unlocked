// meleeunlocked:// links (Windows launcher.cpp link_play_mode and hand_link_to_running_game): Walter's Play buttons
// on yougame.co open meleeunlocked://play/<mode>, which starts the game on that mode's select. Ranked and Unranked
// also start searching with your main. When the game is already open, the request goes to it through
// User/open-request.json (it reads that file once a second) instead of a second game.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_core.h"
#include "core_internal.h"

#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
namespace in = core::internal;

namespace core::links {

std::string play_mode(const std::string& arg) {
  std::string s;
  for (unsigned char c : arg) s += c < 0x80 ? (char)std::tolower(c) : '?';   // the link is ASCII; anything else never matches
  const size_t at = s.find("meleeunlocked://play/");
  if (at == std::string::npos) return {};
  std::string mode = s.substr(at + 21);
  mode = mode.substr(0, mode.find_first_of("\" /?&"));
  for (const char* k : {"ranked", "unranked", "doubles", "ranked-doubles", "friends"}) if (mode == k) return mode;
  return {};
}

namespace {
int link_main(const std::string& mode) {
  if (mode != "ranked" && mode != "unranked") return -1;
  const auto mains = core::yglobby::my_mains();
  return mains.empty() ? -1 : mains.front();
}
bool hand_to_game(const std::string& mode, int character) {
  const fs::path dir = fs::path(in::g_dir) / "User";
  std::error_code ec;
  fs::create_directories(dir, ec);
  const fs::path tmp = dir / "open-request.json.tmp", path = dir / "open-request.json";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << "{\"mode\":\"" << mode << "\",\"char\":" << character << ",\"at\":" << (long long)std::time(nullptr) << "}\n";
    if (!f) return false;
  }
  fs::rename(tmp, path, ec);
  if (ec) { fs::remove(tmp, ec); return false; }
  return true;
}
}  // namespace

bool open(const std::string& link) {
  const std::string mode = play_mode(link);
  if (mode.empty()) return false;
  const int character = link_main(mode);
  if (core::game::running_anywhere(true)) {   // also a game this launcher did not start (a --play start, another copy)
    if (hand_to_game(mode, character)) std::fprintf(stderr, "link: %s handed to the game already open (no second game)\n", mode.c_str());
    return true;
  }
  std::vector<std::string> args{"--open-mode", mode};
  if (character >= 0) args.insert(args.end(), {"--open-char", std::to_string(character)});
  in::play(args);
  return true;
}

}  // namespace core::links
