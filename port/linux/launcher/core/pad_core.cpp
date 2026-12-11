// The launcher with a controller (launcher_core.h core::pad; Windows launcher_pad.cpp reads the same two sources).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_core.h"
#if MELEE_LAUNCHER_GC_ADAPTER
#include "gc_adapter.h"
#endif

#include <SDL.h>

#include <algorithm>
#include <mutex>

namespace core::pad {
namespace {
std::mutex g_mutex;
bool g_active = false;
SDL_GameController* g_controller = nullptr;

float stick(int v) { return std::clamp(v / 100.0f, -1.0f, 1.0f); }   // the adapter, from the stick's rest (Windows: /100)
float sdl_axis(Sint16 v) { return std::clamp(v / 32767.0f, -1.0f, 1.0f); }

State read_sdl() {
  State p;
  SDL_GameControllerUpdate();
  if (g_controller && !SDL_GameControllerGetAttached(g_controller)) { SDL_GameControllerClose(g_controller); g_controller = nullptr; }
  if (!g_controller)
    for (int i = 0; i < SDL_NumJoysticks() && !g_controller; ++i)
      if (SDL_IsGameController(i)) g_controller = SDL_GameControllerOpen(i);
  if (!g_controller) return p;
  auto b = [](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(g_controller, x) != 0; };
  if (b(SDL_CONTROLLER_BUTTON_A)) p.buttons |= 0x0100;
  if (b(SDL_CONTROLLER_BUTTON_B)) p.buttons |= 0x0200;
  if (b(SDL_CONTROLLER_BUTTON_START)) p.buttons |= 0x1000;
  if (b(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) p.buttons |= 0x0001;
  if (b(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) p.buttons |= 0x0002;
  if (b(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) p.buttons |= 0x0004;
  if (b(SDL_CONTROLLER_BUTTON_DPAD_UP)) p.buttons |= 0x0008;
  p.x = sdl_axis(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_LEFTX));
  p.y = -sdl_axis(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_LEFTY));
  p.cx = sdl_axis(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_RIGHTX));
  p.cy = -sdl_axis(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_RIGHTY));
  p.ok = true;
  return p;
}
}  // namespace

void set_active(bool on) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (on == g_active) return;
  g_active = on;
  if (on) {
#if MELEE_LAUNCHER_GC_ADAPTER
    linux_gc::initialize();
#endif
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
  } else {
#if MELEE_LAUNCHER_GC_ADAPTER
    linux_gc::shutdown();   // closes the adapter and libusb: the game can claim it
#endif
    if (g_controller) { SDL_GameControllerClose(g_controller); g_controller = nullptr; }
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  }
}

State read() {
  std::lock_guard<std::mutex> lock(g_mutex);
  State p;
  if (!g_active) return p;
#if MELEE_LAUNCHER_GC_ADAPTER
  MuPadStatus pads[4] = {};
  const unsigned mask = linux_gc::poll(pads);
  for (int port = 0; port < 4; ++port) {   // the first plugged-in port drives the hand
    if (!(mask & (1u << port))) continue;
    const MuPadStatus& s = pads[port];
    p.ok = true;
    p.buttons = s.button & (0x000F | 0x0100 | 0x0200 | 0x1000);
    p.x = stick(s.stick_x); p.y = stick(s.stick_y); p.cx = stick(s.sub_x); p.cy = stick(s.sub_y);
    return p;
  }
#endif
  return read_sdl();
}

}  // namespace core::pad
