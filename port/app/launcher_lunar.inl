// Lunar Melee (lunarmelee.com) uploads for the Windows launcher: the shared uploader (lunar_upload.h) on this
// game's replay folders. Auto-upload starts on (launcher.ini lunarupload=0 turns it off, g_lunar_upload): each
// finished match goes up after it ends, and earlier replays Lunar does not have are queued. The Replays page has its
// tick box (ID_REPLAY_LUNAR), the right-click item and a mark on each card (launcher_replays.inl).
// Included by launcher.cpp after launcher_replays.inl, inside its anonymous namespace: lunar_upload_http.h is
// included at the top of launcher.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later

std::unique_ptr<lunar::Uploader> g_lunar;
std::atomic<bool> g_lunar_changed{false};   // the worker changed something the page shows
std::string g_lunar_roots;                  // the folders last given to the uploader, joined
bool g_lunar_game = false;                  // the game was running at the last tick
std::string g_lunar_said;                   // the last line put on the Replays page's status

std::vector<std::filesystem::path> lunar_roots() {
  // This game's replays only: the replay folder, and Replays beside the launcher when the folder was changed.
  // Never Documents\Slippi (the Slippi Launcher's) nor the unsaved-replays scratch folder.
  std::vector<std::filesystem::path> roots{std::filesystem::u8path(replay_folder())};
  if (!g_replay_folder.empty()) roots.push_back(std::filesystem::u8path(g_dir + "\\Replays"));
  return roots;
}
void lunar_init() {
  if (g_lunar) return;
  lunar::Uploader::Config c;
  c.ledger_path = g_dir + "\\User\\lunar-uploads.json";
  c.user_agent = std::string("MeleeUnlocked/") + MELEE_PORT_VERSION + " (+https://github.com/Hero88go/melee-unlocked)";
  // The launcher's own tests never send a replay anywhere: no answer, the queue waits.
  if (g_launcher_test) c.transport = [](const lunar::Request&) { return lunar::Reply{}; };
  else c.transport = lunar::http_send;
  c.reader = [](const std::string& path, std::vector<uint8_t>& slp) { return slpz::read_replay(path, slp); };
  c.wake = [] { g_lunar_changed = true; };
  g_lunar = std::make_unique<lunar::Uploader>(c);
  g_lunar->set_roots(lunar_roots());
  g_lunar->set_enabled(g_lunar_upload);
  g_lunar->start();
}
// From the window's 500 ms timer.
void lunar_tick() {
  if (!g_lunar) return;
  std::string joined;
  const auto roots = lunar_roots();
  for (const auto& r : roots) joined += lunar::utf8(r) + '\n';
  if (joined != g_lunar_roots) { g_lunar_roots = joined; g_lunar->set_roots(roots); g_lunar->request_scan(); }
  // While the game runs, finished matches are looked for every few seconds; once more when it closes.
  if (g_playing != g_lunar_game) { g_lunar_game = g_playing; g_lunar->set_game_running(g_lunar_game); }
  if (g_lunar_changed.exchange(false) && g_replays[0]) InvalidateRect(g_replays[0], nullptr, FALSE);
  // The page's status line hears when Lunar is closed and when a run of uploads ends, not every step.
  const std::string say = lunar::bar_line(g_lunar->status(), [](const char* english) { return launcher::lang::tx(english); });
  if (!say.empty() && say != g_lunar_said) { g_lunar_said = say; log_line("lunar: %s", say.c_str()); replay_status(say); }
}
void lunar_shutdown() {
  // Not joined: an upload on its way would hold the closing window. The record is written whole, so a request cut
  // off by the exit is only sent again next time.
  if (g_lunar) { g_lunar->request_stop(); (void)g_lunar.release(); }
}
void lunar_toggle() {
  g_lunar_upload = !g_lunar_upload;
  if (g_lunar) g_lunar->set_enabled(g_lunar_upload);
  if (g_replays[17]) InvalidateRect(g_replays[17], nullptr, FALSE);
  if (g_replays[0]) InvalidateRect(g_replays[0], nullptr, FALSE);
  replay_status(launcher::lang::tx(g_lunar_upload ? "Replays upload to Lunar Melee after each match, and earlier ones are queued."
                                                 : "Auto-upload to Lunar Melee is off. Right-click a replay to upload it."));
  save_ini();
}
lunar::State lunar_state(const std::filesystem::path& file) {
  return g_lunar ? g_lunar->state(lunar::utf8(file)) : lunar::State::None;
}
void lunar_upload_one(const std::filesystem::path& file) {
  if (!g_lunar) return;
  replay_status(g_lunar->upload_now(lunar::utf8(file))
                    ? launcher::lang::fill(launcher::lang::tx("Uploading to Lunar Melee: {file}"),
                                           launcher::lang::Args{{"file", lunar::utf8(file.filename())}})
                    : launcher::lang::tx("That replay is already in Lunar Melee or waiting to upload."));
  if (g_replays[0]) InvalidateRect(g_replays[0], nullptr, FALSE);
}
// The right-click menu's Lunar item: 0 "Upload to Lunar Melee", 1 in Lunar already (greyed), 2 waiting or uploading
// (greyed), -1 none (auto-upload sends it). `refused` gets Lunar's reason when it turned this replay down.
int lunar_menu_state(const std::filesystem::path& file, std::wstring* refused) {
  const lunar::State s = lunar_state(file);
  if (s == lunar::State::Rejected && g_lunar) *refused = widen(g_lunar->reason(lunar::utf8(file)));
  if (s == lunar::State::Sent || s == lunar::State::InLunar) return 1;
  if (s == lunar::State::Queued || s == lunar::State::Uploading) return 2;
  if (!g_lunar_upload || s == lunar::State::Rejected || s == lunar::State::Failed) return 0;
  return -1;
}
// The card's mark, right of the file name: text and colour, or an empty text for none.
std::wstring lunar_mark(const std::filesystem::path& file, COLORREF* color) {
  switch (lunar_state(file)) {
    case lunar::State::Queued: *color = C_DIM; return launcher::lang::txw(L"Lunar: waiting");
    case lunar::State::Uploading: *color = C_ACC_HI; return L"\x2191 " + launcher::lang::txw(L"Lunar");
    case lunar::State::Sent:
    case lunar::State::InLunar: *color = RGB(0x5A, 0xC8, 0x8A); return L"\x2713 " + launcher::lang::txw(L"Lunar");
    case lunar::State::Sandbox: *color = C_DIM; return launcher::lang::txw(L"Lunar: checked");
    case lunar::State::Rejected: *color = RGB(0xD9, 0x4A, 0x4A); return L"\x2717 " + launcher::lang::txw(L"Lunar");
    default: return {};
  }
}
