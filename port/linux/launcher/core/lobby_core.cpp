// The launcher core's P2P lobby: the same public peer lobby as the Windows launcher (launcher_lobby_p2p.cpp), so
// Linux and Windows players see each other, chat, and start Slippi Direct matches with each other. The build string
// is the Windows Source Port's, since the two play the same frames. Moved from launcher_linux_lobby.inl (phase 01);
// the drawing stays in the front ends.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_core.h"
#include "core_internal.h"
#include <nlohmann/json.hpp>
#include "launcher_lobby_p2p.h"
#include "slippi_account.h"
#include <algorithm>
#include <filesystem>
#include <memory>
#include <set>
#include <string>

#ifndef MELEE_PORT_VERSION
#define MELEE_PORT_VERSION "dev"
#endif

namespace fs = std::filesystem;

namespace core::internal {
namespace {
std::unique_ptr<launcher::lobby::PeerLobby> g_lobby;
std::string g_lobby_problem;
int g_lobby_character = 2;   // Fox: the character the game is started with for a lobby match
std::set<std::string> g_lobby_launched;

nlohmann::json lobby_profile() {
  nlohmann::json p = nlohmann::json::object();
  if (auto profile = ::slippi::account::resolve(fs::path(g_dir) / "User" / "Slippi")) {
    p["name"] = ::slippi::account::text(profile.data, "displayName");
    p["code"] = ::slippi::account::text(profile.data, "connectCode");
  }
  p["build"] = std::string(MELEE_PORT_VERSION) + ":source";
  p["mains"] = nlohmann::json::array({g_lobby_character});
  p["ready"] = !g_iso.empty();
  p["platform"] = "linux";
  return p;
}

void lobby_go_online() {
  if (g_lobby) return;
  const auto profile = lobby_profile();
  if (profile.value("code", std::string()).empty()) { g_lobby_problem = "Online play needs a Slippi account: log in once in the Slippi Launcher."; return; }
  try {
    g_lobby = std::make_unique<launcher::lobby::PeerLobby>(g_dir);
    g_lobby->join(profile);
    g_lobby_problem.clear();
    status("You are in the online lobby.");
  } catch (const std::exception& e) {
    g_lobby.reset();
    g_lobby_problem = e.what();
  }
}

void lobby_command(const std::string& action, const nlohmann::json& data = nlohmann::json::object()) {
  if (!g_lobby) return;
  try { g_lobby->command(action, data); } catch (const std::exception& e) { status(e.what()); }
}

// An accepted match: start the game on Slippi Direct against that code, as the Windows launcher does.
void lobby_launches() {
  if (!g_lobby) return;
  nlohmann::json launch;
  while (g_lobby->take_launch(launch)) {
    const std::string id = launch.value("request", std::string());
    if (id.empty() || !g_lobby_launched.insert(id).second || playing()) continue;
    const std::string code = launch.value("code", std::string());
    bool valid = !code.empty() && code.size() <= 18 && code.find('#') != std::string::npos;
    for (char c : code) if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '#')) valid = false;
    if (!valid) { status("The match could not start: the opponent's code is not valid."); continue; }
    const int character = std::clamp(launch.value("character", g_lobby_character), 0, 25);
    status("Match accepted. Starting Slippi Direct against " + launch.value("name", code) + "...");
    play({"--lobby-direct", code, "--lobby-character", std::to_string(character)});
  }
}
}  // namespace

// The ImGui launcher took accepted matches only while its Online page was drawn; the core takes them on every
// tick, so a match accepted while another page is open starts at once.
void lobby_tick() {
  if (!g_lobby) return;
  g_lobby->tick();
  lobby_launches();
}
void lobby_shutdown() { g_lobby.reset(); }
}  // namespace core::internal

namespace core::lobby {
namespace in = core::internal;
State state() {
  State s;
  s.online = (bool)in::g_lobby;
  s.problem = in::g_lobby_problem;
  if (!in::g_lobby) return s;
  const nlohmann::json st = in::g_lobby->state();
  s.self = in::g_lobby->id();
  s.invite = in::g_lobby->invite();
  const auto pings = in::g_lobby->pings();
  for (const auto& p : st.value("players", nlohmann::json::array())) {
    if (!p.is_object()) continue;
    Player player;
    player.id = p.value("id", std::string());
    if (player.id == s.self) continue;
    player.name = p.value("name", std::string("?"));
    player.code = p.value("code", std::string());
    player.build = p.value("build", std::string());
    if (const auto ping = pings.find(player.id); ping != pings.end()) player.ping_ms = ping->second;
    s.players.push_back(std::move(player));
  }
  for (const auto& r : st.value("requests", nlohmann::json::array())) {
    if (!r.is_object()) continue;
    Request request;
    request.id = r.value("id", std::string());
    request.state = r.value("state", std::string());
    request.incoming = r.value("to", std::string()) == s.self;
    request.other = r.value(request.incoming ? "from_name" : "to_name", r.value(request.incoming ? "from" : "to", std::string()));
    s.requests.push_back(std::move(request));
  }
  for (const auto& m : st.value("chat", nlohmann::json::array()))
    if (m.is_object()) s.chat.push_back({m.value("name", std::string("?")), m.value("text", std::string())});
  return s;
}
void go_online() { in::lobby_go_online(); }
void leave() {
  in::lobby_command("leave");
  in::g_lobby.reset();
  in::status("You left the lobby.");
}
void challenge(const std::string& player_id) { in::lobby_command("request", {{"target", player_id}, {"mode", "vanilla"}}); }
void accept(const std::string& request_id) { in::lobby_command("accept", {{"request", request_id}}); }
void cancel(const std::string& request_id) { in::lobby_command("cancel", {{"request", request_id}}); }
void send_chat(const std::string& text) {
  if (!text.empty()) in::lobby_command("chat", {{"text", launcher::lobby::clean_chat_text(text)}});
}
int character() { return in::g_lobby_character; }
void set_character(int character) { in::g_lobby_character = std::clamp(character, 0, 25); }
}  // namespace core::lobby
