// Drives core's YouGame sign-in by code and the lobby headless, as the window does, against a local fixture site
// (tools/yougame_fake/fake_site.py). Run with MELEE_LAUNCHER_TEST=1 and MELEE_YOUGAME_SITE=http://127.0.0.1:PORT.
//   lobby_probe <game folder> signin | lists | signout
// Prints what the window would show after each step; exits 1 when a step does not finish.
#include "launcher_core.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
static bool wait_for(const char* what, int seconds, bool (*done)()) {
  for (int i = 0; i < seconds * 10; ++i) {
    core::tick();
    if (done()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  std::printf("timed out: %s\n", what);
  return false;
}
static void print_state() {
  const auto s = core::yougame::state();
  std::printf("yougame: signed_in=%d name=%s code=%s message=%s\n", s.signed_in, s.name.c_str(), s.code.c_str(), s.message.c_str());
}
static void print_lists() {
  const auto d = core::yglobby::current();
  std::printf("lobby: known=%d online=%d waiting=%d/%d/%d me_known=%d me=%s rating=%d tier=%s\n", d.known, d.online,
              d.waiting[0], d.waiting[1], d.waiting[2], d.me_known, d.me.name.c_str(), d.me.rating,
              d.me_tier >= 0 ? core::yglobby::tier_name(d.me_tier) : "-");
  for (const auto& r : d.rooms) std::printf("room: %s %s host=%s %d/%d %s\n", r.code.c_str(), r.name.c_str(), r.host.c_str(), r.players, r.size, r.rules.c_str());
  for (const auto& p : d.players)
    std::printf("player: %s (%s) friend=%d link=%d in_match=%d rating=%d build=%s%s\n", p.name.c_str(), p.code.c_str(), p.friend_, p.link,
                p.in_match, p.rating, core::yglobby::build_name(p.build), p.you ? " you" : "");
}
int main(int argc, char** argv) {
  if (argc < 3) return 2;
  core::init(1, argv);
  core::settings::set_dir(argv[1]);
  core::settings::load_ini();
  if (const char* iso = std::getenv("LOBBY_PROBE_ISO")) core::settings::set_iso(iso);   // the party room needs a disc
  int rc = 0;
  for (int i = 2; i < argc && rc == 0; ++i) {
    const std::string cmd = argv[i];
    std::printf("== %s\n", cmd.c_str());
    if (cmd == "signin") {
      core::yougame::connect_code();
      if (!wait_for("sign-in by code", 30, [] { return core::yougame::state().signed_in; })) rc = 1;
    } else if (cmd == "restore") {   // a fresh start with the saved sign-in: core::init restored it
      if (!wait_for("saved sign-in", 15, [] { return core::yougame::state().signed_in; })) rc = 1;
    } else if (cmd == "lists") {
      core::yglobby::set_view(true);
      if (!wait_for("lobby lists", 30, [] {
            const auto d = core::yglobby::current();
            return d.known && d.me_known && d.players.size() >= 2 && !d.rooms.empty() && d.me.rating > 0;
          })) rc = 1;
      print_lists();
      core::yglobby::set_view(false);
    } else if (cmd == "party") {   // Invite the first friend: your party room opens through YouGame's room
      core::yglobby::set_view(true);
      wait_for("players", 20, [] { return core::yglobby::current().players.size() >= 2; });
      for (const auto& p : core::yglobby::current().players)
        if (p.friend_ && !p.you) { core::yglobby::party_invite(p); break; }
      const bool ok = wait_for("party room", 20, [] { const auto p = core::yglobby::party(); return p.active && !p.code.empty(); });
      const auto p = core::yglobby::party();
      std::printf("party: active=%d code=%s hosting=%d members=%zu invited=%zu feedback=%s\n", p.active, p.code.c_str(), p.hosting,
                  p.members.size(), p.invited.size(), core::yglobby::take_feedback().c_str());
      for (const auto& m : p.members) std::printf("member: %s ready=%d\n", m.name.c_str(), m.ready);
      for (const auto& c : core::yglobby::dm_chats())
        for (const auto& m : c.messages) std::printf("dm to %s: %s\n", c.user.c_str(), m.text.c_str());
      core::yglobby::party_start();
      std::printf("start: %s\n", core::yglobby::take_feedback().c_str());
      core::yglobby::party_leave();
      wait_for("left", 10, [] { return !core::yglobby::party().active; });
      std::printf("after leave: active=%d\n", core::yglobby::party().active);
      if (!ok) rc = 1;
    } else if (cmd == "view") {   // what the game's YouGame page gets (muLobbyView)
      core::yglobby::set_view(true);
      wait_for("lists", 20, [] { return core::yglobby::current().players.size() >= 2; });
      std::printf("view: %s\n", core::friends::lobby_view_json().c_str());
    } else if (cmd == "signout") {
      core::yougame::disconnect();
      if (!wait_for("sign out", 10, [] { return !core::yougame::state().signed_in; })) rc = 1;
    }
    print_state();
  }
  core::shutdown();
  return rc;
}
