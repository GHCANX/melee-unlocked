// The Slippi accounts this install has seen, for the status line's Slippi menu (Windows 1.0.67, nano 12-09: "make it
// switch from MU"). Each account's sign-in file is kept in <dir>/User/Slippi/accounts/<uid>.json when it is read.
// Picking one makes it this install's own User/Slippi/user.json, which the game and launcher read before the Slippi
// Launcher's. A new account still signs in once in the Slippi Launcher (its login is Slippi's).
// Plain std::filesystem and nlohmann, no Win32: the Linux launcher's core uses it; Windows' launcher.cpp has the same
// code inline (moving it to this header is a follow-up that needs a Windows build).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "slippi_account.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace launcher::slippi_accounts {

struct Account { std::string uid, name, code; nlohmann::json data; };

inline std::filesystem::path user_dir(const std::filesystem::path& install) { return install / "User" / "Slippi"; }
inline std::filesystem::path accounts_dir(const std::filesystem::path& install) { return user_dir(install) / "accounts"; }

// Keeps a sign-in file the launcher has read, once per account (an unchanged copy is not written again).
inline void keep(const std::filesystem::path& install, const ::slippi::account::Profile& profile) {
  const std::string uid = ::slippi::account::text(profile.data, "uid");
  if (uid.empty() || uid.size() > 64 ||
      uid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) return;
  std::error_code ec;
  std::filesystem::create_directories(accounts_dir(install), ec);
  const auto file = accounts_dir(install) / (uid + ".json");
  if (auto kept = ::slippi::account::read(file); kept && kept.data == profile.data) return;
  std::ofstream(file, std::ios::binary | std::ios::trunc) << profile.data.dump(2);
}

// Every kept account, sorted by connect code.
inline std::vector<Account> list(const std::filesystem::path& install) {
  std::vector<Account> out;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(accounts_dir(install), ec), end; !ec && it != end; it.increment(ec)) {
    if (it->path().extension() != ".json") continue;
    if (auto p = ::slippi::account::read(it->path()))
      out.push_back({::slippi::account::text(p.data, "uid"), ::slippi::account::text(p.data, "displayName"),
                     ::slippi::account::text(p.data, "connectCode"), p.data});
  }
  std::sort(out.begin(), out.end(), [](const Account& a, const Account& b) { return a.code < b.code; });
  return out;
}

// Makes an account this install's own sign-in.
inline bool use(const std::filesystem::path& install, const Account& account) {
  std::error_code ec;
  std::filesystem::create_directories(user_dir(install), ec);
  std::ofstream f(user_dir(install) / "user.json", std::ios::binary | std::ios::trunc);
  f << account.data.dump(2);
  return bool(f);
}

// "Use the Slippi Launcher's account": the install's own sign-in is kept in the list, then removed, so the Slippi
// Launcher's is read again.
inline bool has_own(const std::filesystem::path& install) { return bool(::slippi::account::read(user_dir(install) / "user.json")); }
inline void use_slippi_launcher(const std::filesystem::path& install) {
  if (auto own = ::slippi::account::read(user_dir(install) / "user.json")) keep(install, own);
  std::error_code ec;
  std::filesystem::remove(user_dir(install) / "user.json", ec);
}

// The Slippi Launcher's own account, read past this install's copy (Windows 1.0.71 slippi_launcher_follow): kept in
// the list, and followed when it changes. The first look only notes it. After a switch in the Slippi Launcher this
// install's own sign-in is kept in the list and removed, so the Slippi Launcher's is used. Returns the connect code
// followed, or "" when nothing changed.
inline std::string follow_slippi_launcher(const std::filesystem::path& install,
                                          const std::vector<std::filesystem::path>& roots = ::slippi::account::launcher_roots()) {
  const auto theirs = ::slippi::account::resolve(accounts_dir(install) / "none", roots);   // no user.json there
  if (!theirs) return {};
  keep(install, theirs);
  const std::string uid = ::slippi::account::text(theirs.data, "uid");
  const auto last_file = accounts_dir(install) / "slippi-launcher-last.txt";
  std::string last;
  { std::ifstream in(last_file); std::getline(in, last); }
  if (last == uid) return {};
  std::ofstream(last_file, std::ios::trunc) << uid;
  if (last.empty()) return {};   // first look: nothing switched
  auto own = ::slippi::account::read(user_dir(install) / "user.json");
  if (!own) return {};
  keep(install, own);
  std::error_code ec;
  std::filesystem::remove(user_dir(install) / "user.json", ec);
  return ::slippi::account::text(theirs.data, "connectCode");
}

}  // namespace launcher::slippi_accounts
