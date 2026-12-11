// The two pieces of the Windows lobby page's neighbours that launcher_yglobby.cpp calls, for the Linux core:
// your mains, kept in <game>/lobby-profile.json "mains" exactly as launcher_lobby.cpp keeps them (every other field
// of that file stays as it is), and launcher_melee_look's text, which only draws (a no-op here; see win_ui.h).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_lobby.h"
#include "launcher_melee_look.h"
#include "../launcher_core.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <mutex>

namespace launcher::lobby {
namespace {
std::mutex g_mutex;
std::filesystem::path profile() { return std::filesystem::u8path(core::settings::dir() + "/lobby-profile.json"); }
nlohmann::json read_profile() {
  std::ifstream f(profile());
  nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
  return j.is_object() ? j : nlohmann::json::object();
}
}  // namespace
std::vector<int> saved_mains() {
  std::lock_guard<std::mutex> lock(g_mutex);
  const nlohmann::json config = read_profile();
  std::vector<int> v;
  if (config.count("mains") && config["mains"].is_array())
    for (const auto& x : config["mains"])
      if (x.is_number_integer() && x.get<int>() >= 0 && x.get<int>() < 26 && v.size() < 3) v.push_back(x.get<int>());
  if (v == std::vector<int>{2, 20, 9}) v.clear();   // the old Profile page's preselection, never changed
  return v;
}
void save_mains(const std::vector<int>& mains) {
  std::lock_guard<std::mutex> lock(g_mutex);
  nlohmann::json config = read_profile();
  config["mains"] = mains;
  std::ofstream(profile()) << config.dump(2);
}
}  // namespace launcher::lobby

namespace launcher::melee_look {
bool text(HDC, const std::wstring&, RECT, HFONT, COLORREF, UINT) { return false; }
}  // namespace launcher::melee_look
