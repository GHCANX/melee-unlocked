// The launcher core's P2P lobby: the same public peer lobby as the Windows launcher (launcher_lobby_p2p.cpp), so
// Linux and Windows players see each other, chat, and start Slippi Direct matches with each other. The build string
// is the Windows Source Port's, since the two play the same frames. Moved from launcher_linux_lobby.inl;
// the drawing stays in the front ends.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_core.h"
#include "core_internal.h"
#include <nlohmann/json.hpp>
#include "launcher_lobby_p2p.h"
#include "launcher_lang.h"
#include "replay_slpz.h"
#include "slippi_account.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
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
std::set<std::string> g_replay_offers_shown;   // incoming replay offers the front end has asked about
unsigned g_lobby_notice_seq = 0;              // the last lobby notice put on the status line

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
  // What became of a replay sent or offered (sent, saved, declined, failed) goes on the status line, as the Windows
  // lobby shows its notices. The offer itself is asked about by the front end (take_replay_offer).
  const nlohmann::json st = g_lobby->state();
  for (const auto& n : st.value("notices", nlohmann::json::array())) {
    if (!n.is_object() || n.value("seq", 0u) <= g_lobby_notice_seq) continue;
    g_lobby_notice_seq = n.value("seq", 0u);
    const std::string kind = n.value("kind", std::string());
    if (kind.rfind("replay_", 0) == 0 && kind != "replay_offer") status(n.value("text", std::string()));
  }
}
void lobby_shutdown() { g_lobby.reset(); }
bool lobby_transferring() { return g_lobby && g_lobby->transferring(); }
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

std::vector<ReplayTarget> replay_targets() {
  std::vector<ReplayTarget> out;
  if (!in::g_lobby) return out;
  const nlohmann::json st = in::g_lobby->state();
  std::set<std::string> seen;
  for (const char* list : {"friends", "players"})
    for (const auto& p : st.value(list, nlohmann::json::array())) {
      if (!p.is_object() || !p.value("replays", false)) continue;
      const std::string id = p.value("id", std::string());
      if (id.empty() || id == in::g_lobby->id() || !seen.insert(id).second) continue;
      out.push_back({id, p.value("name", std::string("?"))});
    }
  return out;
}

bool send_replay(const std::string& player_id, const std::string& path) {
  if (!in::g_lobby) { in::status(launcher::lang::tr("lobby.replay.no_players")); return false; }
  std::string send_path = path, name = fs::u8path(path).filename().u8string();
  fs::path temp;
  // A .slp goes compressed: 8 to 12 times fewer chunks. The other player's launcher reads .slpz like .slp.
  if (fs::u8path(path).extension() == ".slp") {
    std::vector<uint8_t> slp, slpz;
    if (::slpz::read_replay(path, slp) && ::slpz::compress(slp, slpz)) {
      std::error_code ec;
      temp = fs::temp_directory_path(ec) / ("mu-replay-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(slp.size()) + ".slpz");
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      if (out.write(reinterpret_cast<const char*>(slpz.data()), std::streamsize(slpz.size())) && out.flush()) {
        send_path = temp.u8string();
        name = fs::u8path(path).stem().u8string() + ".slpz";
      }
    }
  }
  bool ok = true;
  try {
    in::g_lobby->command("replay_send", {{"target", player_id}, {"path", send_path}, {"name", name}});
  } catch (const std::exception& e) {
    in::status(e.what());
    ok = false;
  }
  if (!temp.empty()) { std::error_code ec; fs::remove(temp, ec); }   // the lobby read the file into memory
  return ok;
}

bool take_replay_offer(ReplayOffer& offer) {
  if (!in::g_lobby) return false;
  const nlohmann::json st = in::g_lobby->state();
  for (const auto& t : st.value("replays", nlohmann::json::array())) {
    if (!t.is_object() || t.value("outgoing", true) || t.value("state", std::string()) != "incoming") continue;
    const std::string id = t.value("id", std::string());
    if (!in::g_replay_offers_shown.insert(id).second) continue;
    const double size = t.value("size", 0.0);
    char text[32];
    if (size >= 1024 * 1024) std::snprintf(text, sizeof text, "%.1f MB", size / (1024.0 * 1024.0));
    else std::snprintf(text, sizeof text, "%d KB", int((size + 1023) / 1024));
    offer = {id, t.value("name", std::string("?")), t.value("file", std::string()), text};
    return true;
  }
  return false;
}

void answer_replay(const std::string& id, bool accept) {
  if (!in::g_lobby) return;
  try {
    if (accept) in::g_lobby->command("replay_accept", {{"id", id}, {"folder", (fs::u8path(in::replay_dir()) / "Received").u8string()}});
    else in::g_lobby->command("replay_decline", {{"id", id}});
  } catch (const std::exception& e) {
    in::status(e.what());
  }
}
}  // namespace core::lobby
