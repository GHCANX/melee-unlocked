// Drives the core mod manager headless, as the Mods page does, and prints each card after every step.
//   mods_probe <game folder> <disc> <command>...
// Commands: cards | install <file> | link <file> | press <id> <primary|second|remove|toggle|fifth> | rescan | wait
#include "launcher_core.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
using core::mods::Slot;
static void wait_idle() {
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  for (int i = 0; i < 6000 && core::mods::busy(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
}
static void print() {
  for (const auto& c : core::mods::cards()) {
    std::printf("[%s] %s%s | %s | %s", c.id.c_str(), c.check ? "(v) " : "", c.name.c_str(), c.state.c_str(), c.line.c_str());
    for (const auto* b : {&c.primary, &c.second, &c.remove, &c.toggle, &c.fifth})
      if (b->shown) std::printf(" <%s%s>", b->label.c_str(), b->enabled ? "" : " off");
    std::printf("\n");
  }
  core::mods::Tone t;
  std::printf("footer: %s\nsummary: %s\n", core::mods::footer(&t).c_str(), core::mods::summary().c_str());
}
int main(int argc, char** argv) {
  if (argc < 4) return 2;
  core::settings::set_dir(argv[1]);
  core::settings::load_ini();
  if (*argv[2]) core::settings::set_iso(argv[2]);
  core::mods::rescan();
  wait_idle();
  for (int i = 3; i < argc; ++i) {
    const std::string cmd = argv[i];
    std::printf("== %s%s%s\n", cmd.c_str(), i + 1 < argc && cmd != "cards" && cmd != "rescan" && cmd != "wait" ? " " : "",
                i + 1 < argc && cmd != "cards" && cmd != "rescan" && cmd != "wait" ? argv[i + 1] : "");
    if (cmd == "install") core::mods::install_file(argv[++i]);
    else if (cmd == "link") core::mods::link_file(argv[++i]);
    else if (cmd == "rescan") core::mods::rescan();
    else if (cmd == "press") {
      const std::string id = argv[++i], s = argv[++i];
      core::mods::press(id, s == "primary" ? Slot::Primary : s == "second" ? Slot::Second : s == "remove" ? Slot::Remove
                                : s == "toggle" ? Slot::Toggle : Slot::Fifth);
    }
    wait_idle();
    print();
  }
  return 0;
}
