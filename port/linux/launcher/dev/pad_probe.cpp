// pad_probe: the launcher's controller reader (core::pad, the same code the Qt window's PadInput polls) on whatever
// is plugged in, without a window. Prints each change of buttons or a stick for <seconds>, then lets the adapter go
// and checks it can be opened again (the hand-off to the game).
//   pad_probe [seconds]
#include "launcher_core.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

int main(int argc, char** argv) {
  const double seconds = argc > 1 ? std::atof(argv[1]) : 20;
  core::pad::set_active(true);
  core::pad::State last;
  int reads = 0, ok_reads = 0, changes = 0;
  unsigned seen = 0;
  float max_x = 0, max_y = 0, max_cx = 0, max_cy = 0;
  const auto start = std::chrono::steady_clock::now();
  while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds) {
    const core::pad::State p = core::pad::read();
    ++reads;
    if (p.ok) ++ok_reads;
    seen |= p.buttons;
    max_x = std::fmax(max_x, std::fabs(p.x)); max_y = std::fmax(max_y, std::fabs(p.y));
    max_cx = std::fmax(max_cx, std::fabs(p.cx)); max_cy = std::fmax(max_cy, std::fabs(p.cy));
    auto moved = [](float a, float b) { return std::fabs(a - b) > 0.15f; };
    if (p.ok != last.ok || p.buttons != last.buttons || moved(p.x, last.x) || moved(p.y, last.y) || moved(p.cx, last.cx) ||
        moved(p.cy, last.cy)) {
      std::printf("%7.2fs ok=%d buttons=0x%04x stick=(%+.2f,%+.2f) c=(%+.2f,%+.2f)\n",
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), p.ok, p.buttons, p.x, p.y,
                  p.cx, p.cy);
      std::fflush(stdout);
      ++changes;
      last = p;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
  }
  core::pad::set_active(false);
  const bool off = !core::pad::read().ok;
  core::pad::set_active(true);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  bool again = false;
  for (int i = 0; i < 50 && !again; ++i) { again = core::pad::read().ok; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
  core::pad::set_active(false);
  std::printf("reads %d, with a controller %d, changes %d, buttons seen 0x%04x, max |stick| %.2f %.2f |c| %.2f %.2f, "
              "let go %s, opened again %s\n", reads, ok_reads, changes, seen, max_x, max_y, max_cx, max_cy,
              off ? "yes" : "no", again ? "yes" : "no");
  return ok_reads ? 0 : 1;
}
