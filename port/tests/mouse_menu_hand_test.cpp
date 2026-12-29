// SPDX-License-Identifier: GPL-2.0-or-later
// The menus' pointer (host/mouse_menu.cpp) is the character select's hand: the glove from navy to white, the player's
// label on its cuff in the player's colour, the select's size, the fingertip as its spot. Its pictures are found through
// the disc file's own table, so a disc that keeps them elsewhere works too. Off until the player turns it on.
// MU_HAND_FILE=<MnSlChr.usd> MU_HAND_OUT=<file.ppm> also writes the real one's picture.
#include "host/host.h"
#include "host/mouse_menu.h"
#include "host/test_env.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static std::vector<uint8_t> g_file;
static uint32_t g_retrace = 100;
namespace host {
void log(const char*, ...) {}
bool disc_find_file(const std::string&, uint32_t* off, uint32_t* size) { *off = 0; *size = (uint32_t)g_file.size(); return !g_file.empty(); }
bool disc_read(uint32_t, void* dst, uint32_t size) { std::memcpy(dst, g_file.data(), size); return true; }
void current_scene(uint32_t* major, uint32_t* minor, uint32_t* frame) { *major = 1; *minor = 0; *frame = 0; }
uint32_t retrace_count() { return g_retrace; }
void refresh_pointer() {}
}

static void put(size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) g_file[0x20 + o + i] = (uint8_t)(v >> (24 - 8 * i)); }
// A file with the select's structure and other places: the glove solid at intensity `glove`, the labels solid white.
static void build(uint8_t glove) {
  const uint32_t data = 0x20000;
  g_file.assign(0x20 + data + 0x40, 0);
  const auto head = [](size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) g_file[o + i] = (uint8_t)(v >> (24 - 8 * i)); };
  head(0, (uint32_t)g_file.size()); head(4, data); head(8, 0); head(12, 1);
  head(0x20 + data, 0x100);                       // the table, not at 0
  put(0x100 + 0x28, 0x200);                       // the hand's animation
  put(0x200, 0x210); put(0x210, 0x220);           // child, child: the glove's part
  put(0x220 + 4, 0x230);                          // next: the label's
  const auto part = [](uint32_t at, uint32_t anim, uint32_t tex, uint32_t list, uint32_t image, uint32_t pixels, uint32_t bytes, int n, uint32_t dims, uint32_t format) {
    put(at + 8, anim); put(anim + 8, tex); put(tex + 12, list);
    for (int i = 0; i < n; ++i) { put(list + 4 * i, image + 0x20 * i); put(image + 0x20 * i, pixels + bytes * i); put(image + 0x20 * i + 4, dims); put(image + 0x20 * i + 8, format); }
  };
  part(0x220, 0x300, 0x310, 0x330, 0x400, 0x8000, 72 * 96 * 2, 3, 72u << 16 | 96, 3);
  part(0x230, 0x340, 0x350, 0x370, 0x500, 0x18000, 32 * 24, 4, 32u << 16 | 24, 2);
  for (size_t i = 0; i < 72 * 96 * 3; ++i) { g_file[0x20 + 0x8000 + 2 * i] = 255; g_file[0x20 + 0x8000 + 2 * i + 1] = glove; }
  std::memset(&g_file[0x20 + 0x18000], 0xFF, 32 * 24 * 4);
}

int main() {
  using namespace host::mouse_menu;
  if (const char* path = std::getenv("MU_HAND_FILE")) {
    std::ifstream f(path, std::ios::binary);
    g_file.assign(std::istreambuf_iterator<char>(f), {});
    on_client_size(1440, 1080);
    HandImage im;
    CHECK(hand_image(0, hand_height(), &im));
    std::ofstream out(std::getenv("MU_HAND_OUT"), std::ios::binary);
    out << im.w << " " << im.h << " " << im.hot_x << " " << im.hot_y << "\n";
    out.write((const char*)im.argb.data(), (std::streamsize)im.argb.size() * 4);
    return 0;
  }
  CHECK(!enabled() && !on());                      // off until the player turns it on (owner 12-29)
  build(0);
  on_client_size(1440, 1080);
  CHECK(hand_height() == 183);                     // the select's: 9.6 units of 19.031 lines each
  on_client_size(2560, 1440);
  CHECK(hand_height() == 244);
  set_game_rect(0, 180, 1440, 1260);               // a tall window: by the picture, not the window
  CHECK(hand_height() == 183);
  HandImage im;
  CHECK(hand_image(0, 183, &im) && im.w == 137 && im.h == 183);
  const auto at = [&](float ux, float uy) { return im.argb[(size_t)(uy / 9.6f * im.h) * im.w + (size_t)(ux / 7.2f * im.w)]; };
  CHECK(at(6.0f, 2.0f) == 0xFF000033);             // the glove's dark end is navy, not black
  CHECK(at(3.0f, 5.8f) == 0xFFFF3333);             // the label: P1 is red
  CHECK(im.hot_y == 0 || im.hot_y == 1);
  set_enabled(true);
  g_file.clear();
  host::PadState pads[4]{};
  pads[0].err = -1;                                // the first controller plugged in is the second port's
  apply(pads);
  std::printf("mouse menu hand: ok\n");
  return 0;
}
