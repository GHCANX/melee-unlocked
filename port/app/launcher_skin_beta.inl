// "Beta: new lobby system" (launcher_beta.h, owner 12-04): the Brawl Online look's Play page and rail as the owner's
// picks RS7 (rooms with open seats and coloured settings, a chat column with join cards) and PF2 (your party on top
// of the rail, friends then everyone, a right-click menu on a player). Included by launcher_skin.cpp inside its
// namespace; nothing here runs unless the beta is on. Data is the same lobby feed as the stable page: rooms, players
// and your game's room (User/lobby-now.json). Public chat needs YouGame (not live yet): the typing line says so.
// SPDX-License-Identifier: GPL-2.0-or-later

// g_beta, g_chat_times and the player menu's g_pmenu are declared at the top of launcher_skin.cpp.
// The chat's join cards: each public room the first time this launcher saw it open, in that order.
struct SeenRoom { std::wstring code; SYSTEMTIME at{}; };
std::vector<SeenRoom> g_seen_rooms;

// LR5: every setting as a coloured word, each once (mode purple, seats and format cyan, 20XX orange, items green,
// tap jump blue, stocks pink).
const COLORREF kWordMode = RGB(0xB1, 0x9C, 0xFF), kWordSeats = RGB(0x6C, 0xD6, 0xEA), kWord20xx = RGB(0xF2, 0xA6, 0x5A),
               kWordItems = RGB(0x7F, 0xDB, 0x8B), kWordTap = RGB(0x80, 0xB8, 0xFF), kWordStocks = RGB(0xFF, 0x93, 0xCB);
COLORREF word_colour(const std::wstring& w0) {
  std::wstring w = w0; for (auto& c : w) c = (wchar_t)towlower(c);
  if (w.find(L"20xx") != std::wstring::npos) return kWord20xx;
  if (w.find(L"item") != std::wstring::npos) return kWordItems;
  if (w.find(L"tap jump") != std::wstring::npos) return kWordTap;
  if (w.find(L"stock") != std::wstring::npos) return kWordStocks;
  if (w.find(L"seat") != std::wstring::npos || w.find(L"bo") == 0 || w.find(L"ft") == 0 || w.find(L"v") == 1) return kWordSeats;
  return kWordSeats;
}
std::wstring mode_word(const launcher::yglobby::Room& r) {
  if (r.native_mode == L"squad") return L"Squad Strike";
  if (r.native_mode == L"triples" || r.size == 6) return r.mode == 1 ? L"3v3" : L"FFA";
  return r.mode == 1 ? L"Teams" : r.mode == 2 ? L"FFA" : L"1v1";
}
// The room's rules, split into words ("Items off, Tap jump off" -> two), "Standard" dropped (it says nothing).
std::vector<std::wstring> rule_words(const std::wstring& rules) {
  std::vector<std::wstring> out; std::wstring cur;
  auto push = [&] { while (!cur.empty() && cur.front() == L' ') cur.erase(0, 1); while (!cur.empty() && cur.back() == L' ') cur.pop_back();
                    if (!cur.empty() && cur != L"Standard") out.push_back(cur); cur.clear(); };
  for (wchar_t c : rules) { if (c == L',' || c == L';' || c == L'·' || c == L'|') push(); else cur += c; }
  push(); return out;
}
// One line of coloured words after `x`, each once; cut where the room ends. Returns the end.
double words_line(HDC dc, const std::vector<std::pair<std::wstring, COLORREF>>& words, double x, double y, double right) {
  for (size_t i = 0; i < words.size(); ++i) {
    const double w = text_w(dc, g_f12, words[i].first) * 96.0 / dpi();
    // 12-06 (the M8 / M10 divider narrows the rows): a setting that does not fit whole is left out, never cut
    if (i) { const double dw = text_w(dc, g_f12, kDot) * 96.0 / dpi(); if (x + dw + w > right) break; x += tx(dc, kDot, x, y, g_f12, P.dim) * 96.0 / dpi(); }
    if (x + w > right) { tx(dc, words[i].first, x, y, g_f12, words[i].second, std::max(8.0, right - x)); return right; }
    x += tx(dc, words[i].first, x, y, g_f12, words[i].second) * 96.0 / dpi();
  }
  return x;
}
// An open seat: a dashed ring (RS6), in mockup coordinates.
void open_seat(HDC dc, double x, double y, double d) {
  Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
  const double k = dpi() / 96.0; Gdiplus::Pen pen(gc(P.dim, 200), (float)(1.2 * k)); pen.SetDashStyle(Gdiplus::DashStyleDash);
  g.DrawEllipse(&pen, (float)((x + 0.6) * k), (float)((y + 0.6) * k), (float)((d - 1.2) * k), (float)((d - 1.2) * k));
}
// Who is in, then a ring per open seat; "vs" between the sides of a team room.
double seats(HDC dc, const launcher::yglobby::Room& r, double x, double y, double px, double right) {
  const int size = std::clamp(r.size, 1, 6), in = std::clamp(r.players, 0, size);
  const int half = r.mode == 1 || size == 6 ? size / 2 : 0;
  for (int k = 0; k < size && x + px <= right; ++k) {
    if (half && k == half) { x += 3; x += tx(dc, L"vs", x, y + (px - 15) / 2, g_f12, P.dim) * 96.0 / dpi() + 3; }
    if (k < in) {
      const int main = k < (int)r.members.size() ? r.members[k] : -1;
      avatar(dc, main, x, y, px, std::string(), main < 0 && k == 0 ? (r.host.empty() ? r.name : r.host) : std::wstring());
    } else open_seat(dc, x, y, px);
    x += px + 3;
  }
  return x;
}
std::wstring clock_text(const SYSTEMTIME& t) { const int h = t.wHour % 12 == 0 ? 12 : t.wHour % 12; wchar_t b[16]; swprintf_s(b, L"%d:%02d", h, t.wMinute); return b; }
void note_rooms(const launcher::yglobby::Data& d) {
  for (const auto& r : d.rooms) {
    if (r.code.empty() || std::any_of(g_seen_rooms.begin(), g_seen_rooms.end(), [&](const SeenRoom& s) { return s.code == r.code; })) continue;
    SeenRoom s; s.code = r.code; GetLocalTime(&s.at); g_seen_rooms.push_back(s);
  }
  if (g_seen_rooms.size() > 60) g_seen_rooms.erase(g_seen_rooms.begin(), g_seen_rooms.begin() + (g_seen_rooms.size() - 60));
}
const launcher::yglobby::Room* room_by_code(const launcher::yglobby::Data& d, const std::wstring& code, int* index = nullptr) {
  for (size_t i = 0; i < d.rooms.size(); ++i) if (d.rooms[i].code == code) { if (index) *index = (int)i; return &d.rooms[i]; }
  return nullptr;
}
// The row's Join / Watch / Full, as the stable page decides it.
void room_button(HDC dc, const launcher::yglobby::Room& r, int i, double x, double y, double w, double h) {
  if (r.in_game) return;   // owner 12-05 (FINAL-PICKS): no Watch until YouGame has watching; hidden, never shown broken
  else if (r.players >= r.size) { line_box(dc, x, y, w, h, 6, P.line_strong); tx(dc, L"Full", x, y + (h - 17) / 2, g_f13, P.dim, w, DT_CENTER); }
  else outline_button(dc, x, y, w, h, L"Join", true, false, A_ROOM, i);
}

// ---------------------------------------------------------------- RS7: rooms (left) and chat (right)
// M8 / M10 (owner's picks): a divider between the two panels drags sideways; rooms 360 to 478 wide (chat 230 at least),
// 425 by default (RS7's). The panels span 244..964 with a 12 px gap.
bool beta_create_showing();   // the Create room dialog is open (below)
double kRoomsL = 244, kRoomsW = 425, kChatL = 681, kChatW = 283;
double g_split = 425;
bool g_split_drag = false;
void split_to(double pointer_x) {
  g_split = std::clamp(pointer_x - 6 - kRoomsL, 360.0, 478.0);
}
void split_layout() { kRoomsW = g_split; kChatL = kRoomsL + kRoomsW + 12; kChatW = 964 - kChatL; }
void beta_rooms(HDC dc, const launcher::yglobby::Data& d, double rt, double rb) {
  line_box(dc, kRoomsL, rt, kRoomsW, rb - rt, 10, P.line_strong);
  mt(dc, L"Public rooms", 261, rt + 21, 23, RGB(255, 255, 255));
  const bool in_room = !launcher::room::current().code.empty();
  // owner 12-06: "Leave room" beside "No public rooms" read as nonsense. A private party room has its own Leave on
  // the party card: no button here then; Leave room only when your room is one of the listed public rooms.
  bool listed = false;
  if (in_room) { const std::string c = launcher::room::current().code; for (const auto& r : d.rooms) if (r.code == std::wstring(c.begin(), c.end())) listed = true; }
  if (!in_room || listed) {
    const wchar_t* room_label = in_room ? L"Leave room" : L"Create room";
    const double cw = mw(dc, room_label, 21) * 96.0 / dpi() + 30, cx = kRoomsL + kRoomsW - 18 - cw;
    frame_button(dc, cx, rt + 14, cw, 32, room_label, 21, in_room ? A_LEAVE_ROOM : A_CREATE);
  }
  hline(dc, kRoomsL + 1, rt + 59, kRoomsW - 2, P.soft_page);
  // The code box lives in the chat's typing line on this page (OJ: a name, a room code or a link).
  double y = rt + 60;
  if (!d.known || d.rooms.empty()) {
    RECT r = R(kRoomsL + 20, y + 30, kRoomsW - 40, 60); HGDIOBJ o = SelectObject(dc, g_f13); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, P.dim);
    const std::wstring s = d.known ? L10(L"No public rooms right now. Create one!") : status_line(L"public rooms");
    DrawTextW(dc, s.c_str(), -1, &r, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, o);
    return;
  }
  Scroll& s = g_list_scroll; s.area = R(kRoomsL, y, kRoomsW, rb - y); s.total = (int)d.rooms.size(); s.skip = std::clamp(s.skip, 0, std::max(0, s.total - 1)); s.fit = 0;
  const double row_h = 57.5, right = kRoomsL + kRoomsW;
  for (int i = s.skip; i < (int)d.rooms.size(); ++i) {
    const auto& r = d.rooms[i]; if (y + row_h > rb - 2) break;
    ++s.fit;
    if (i > s.skip) hline(dc, kRoomsL + 1, y - 1, kRoomsW - 2, P.soft_page);
    // the name and the seats stop 8 px short of the count (owner 12-04: "Luna's Friends room" ran over "4/6"); a
    // six-seat room keeps all its rings (they stopped at x 400)
    // LR5 (12-06): the count, then a status word (Waiting green, In game amber, Full dim), then the button
    const std::wstring status = r.in_game ? L"In game" : r.players >= r.size ? L"Full" : L"Waiting";
    const double stw = text_w(dc, g_f13, status) * 96.0 / dpi(), st_x = right - 75 - stw, cnt_r = st_x - 8;
    const double info_r = cnt_r - 34 - 8;
    mt(dc, r.name, 261, y + 11, 19, RGB(240, 240, 240), info_r - 261);
    double sx = seats(dc, r, 261, y + 30, 18, info_r - 6) + 5;
    std::vector<std::pair<std::wstring, COLORREF>> words;
    words.push_back({r.host.empty() ? r.code : r.host, P.dim});
    if (r.build > 0 && r.build < 4) words.push_back({kBuild[r.build], kBuildCol[r.build]});
    words.push_back({mode_word(r), kWordMode});
    if (r.size > 2 && r.size != 4 && r.mode != 1) words.push_back({std::to_wstring(r.size) + L" seats", kWordSeats});
    for (const auto& w : rule_words(r.rules)) words.push_back({w, word_colour(w)});
    words_line(dc, words, sx, y + 31, info_r);   // measured 12-05: on the seat icons' centre line within 1.5 px
    // owner 12-05: the count, its dot and the button on the row's own middle (y + 28.75), measured on captures (the count
    // sat 2.5 px under the button's middle)
    tx(dc, std::to_wstring(r.players) + L"/" + std::to_wstring(r.size), cnt_r - 34, y + 18.75, g_f13, P.text2, 34, DT_RIGHT);
    tx(dc, status, st_x, y + 18.75, g_f13, r.in_game ? kAmber : r.players >= r.size ? P.dim : kOk);
    room_button(dc, r, i, right - 67, y + row_h / 2 - 13, 52, 26);
    y += row_h;
  }
  scrollbar(dc, s, right - 7, rt + 64, rb - rt - 70);
}
// One join card (OM11 / RS7): when, who hosts, the room, its settings, its seats and Join.
double join_card(HDC dc, const launcher::yglobby::Data& d, const SeenRoom& seen, double y) {
  int index = -1; const auto* r = room_by_code(d, seen.code, &index); if (!r) return y;
  const double x = kChatL + 9, w = kChatW - 18, h = 96;
  box(dc, x, y, w, h, 7, &P.raised, &P.accent);
  double hx = x + 10;
  if (g_chat_times) hx += tx(dc, clock_text(seen.at), hx, y + 8, g_f12, P.dim) * 96.0 / dpi() + 6;
  const std::wstring host = r->host.empty() ? r->name : r->host;
  hx += tx(dc, host, hx, y + 8, g_f13b, RGB(255, 255, 255), x + w - 10 - hx) * 96.0 / dpi();
  tx(dc, L" is hosting", hx, y + 8, g_f13, P.text2, std::max(1.0, x + w - 10 - hx));
  tx(dc, r->name, x + 10, y + 26, g_f13b, RGB(255, 255, 255), w - 20);
  std::vector<std::pair<std::wstring, COLORREF>> words{{mode_word(*r), kWordMode}};
  for (const auto& wd : rule_words(r->rules)) words.push_back({wd, word_colour(wd)});
  words_line(dc, words, x + 10, y + 45, x + w - 10);
  double dx = x + 12;
  for (int k = 0; k < std::clamp(r->size, 1, 6); ++k, dx += 10) dot(dc, dx, y + 77, 6, k < r->players ? kOk : P.line_strong);
  tx(dc, std::to_wstring(r->players) + L"/" + std::to_wstring(r->size), dx + 4, y + 69, g_f12, P.text2);
  if (r->in_game) {}   // owner 12-05 (FINAL-PICKS): no Watch until YouGame has watching
  else if (r->players >= r->size) { line_box(dc, x + w - 116, y + 64, 106, 24, 6, P.line_strong); tx(dc, L"Full", x + w - 116, y + 67, g_f13, P.dim, 106, DT_CENTER); }
  else outline_button(dc, x + w - 116, y + 64, 106, 24, L"Join", true, false, A_ROOM, index);
  return y + h + 8;
}
void beta_chat(HDC dc, const launcher::yglobby::Data& d, double rt, double rb) {
  line_box(dc, kChatL, rt, kChatW, rb - rt, 10, P.line_strong);
  mt(dc, L"Chat", kChatL + 16, rt + 21, 23, RGB(255, 255, 255));   // follows the divider (M8 / M10)
  if (d.known) tx(dc, fill(L"{} online", std::to_wstring(d.online)), kChatL + 16 + mw(dc, L"Chat", 23) * 96.0 / dpi() + 14, rt + 23, g_f12, P.dim);
  hline(dc, kChatL + 1, rt + 59, kChatW - 2, P.soft_page);
  // Owner 12-04: the Join bar at the top (OJ1F's place), the chat's own line at the bottom; no Times switch.
  const double jy = rt + 68;
  box(dc, kChatL + 11, jy, kChatW - 22, 32, 7, &P.page, &P.line_strong);
  const double jw = text_w(dc, g_f13b, L"Join") * 96.0 / dpi() + 16, jx = kChatL + kChatW - 15 - jw;
  { const RECT j = R(jx, jy + 3, jw, 26); hit(j, A_JOIN_CODE); if (is_hot(A_JOIN_CODE, 0)) fill_box(dc, jx, jy + 3, jw, 26, 5, P.raised);
    tx(dc, L"Join", jx + 8, jy + 7.5, g_f13b, P.accent); }
  if (g_code) {
    if (beta_create_showing()) { if (IsWindowVisible(g_code)) ShowWindow(g_code, SW_HIDE); }   // never over the Create room dialog
    else place_edit(g_code, RECT{X(kChatL + 21), X(jy + 8), X(jx - 4), X(jy + 8) + X(17)});
    SendMessageW(g_code, EM_SETCUEBANNER, TRUE, (LPARAM)L10(L"Name, code or invite link").c_str());
  }
  // Owner 12-06: public chat (YouGame's #general for the game, gameChat in the SDK), the same look as the rest; the
  // typing line at the bottom, the newest line just above it, join cards on top of the column.
  const auto pc = launcher::yglobby::public_chat();
  const double iy = rb - 8, line_h = 34;
  box(dc, kChatL + 11, iy - line_h, kChatW - 22, line_h - 2, 7, &P.page, &P.line_strong);
  if (g_pub_edit) {
    if (beta_create_showing() || !pc.signed_in) { if (IsWindowVisible(g_pub_edit)) ShowWindow(g_pub_edit, SW_HIDE); }
    else { place_edit(g_pub_edit, RECT{X(kChatL + 21), X(iy - line_h + 8), X(kChatL + kChatW - 21), X(iy - line_h + 8) + X(17)}); g_pub_drawn = true; }
  }
  if (!pc.signed_in) tx(dc, L10(L"Sign in to YouGame to chat with everyone."), kChatL + 21, iy - line_h + 8, g_f13, P.dim, kChatW - 42);
  double msg_bottom = iy - line_h - 6;
  if (!pc.note.empty()) { tx(dc, pc.note, kChatL + 18, msg_bottom - 18, g_f12, kAmber, kChatW - 36); msg_bottom -= 22; }
  // Join cards, newest at the bottom of their block, at most one row above the chat lines.
  note_rooms(d);
  const double top = jy + 40;
  std::vector<const SeenRoom*> live;
  for (const auto& s : g_seen_rooms) if (room_by_code(d, s.code)) live.push_back(&s);
  double lines_top = top;
  if (!live.empty()) { join_card(dc, d, *live.back(), top); lines_top = top + 104; }
  double y = msg_bottom;
  for (auto it = pc.lines.rbegin(); it != pc.lines.rend(); ++it) {
    const double h = 38;
    if (y - h < lines_top) break;
    y -= h;
    tx(dc, it->name, kChatL + 18, y, g_f12, it->mine ? kOk : P.accent, kChatW - 36);
    tx(dc, it->body, kChatL + 18, y + 16, g_f13, P.text, kChatW - 36);
  }
  if (pc.lines.empty() && live.empty()) {
    RECT r = R(kChatL + 18, top + 20, kChatW - 36, 120); HGDIOBJ o = SelectObject(dc, g_f13); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, P.dim);
    const std::wstring s = L10(pc.loaded ? L"No messages yet. Say hi to everyone playing Melee Unlocked." : L"Loading the chat...");
    DrawTextW(dc, s.c_str(), -1, &r, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, o);
  }
}
void beta_play_page(HDC dc, const launcher::yglobby::Data& d, double bottom) {
  // The heading, Play Melee, the queues and your rank are the stable page's (RS7 keeps them as they are).
  const double rt = 226, rb = bottom - (g_cb.status ? 50 : 18);
  split_layout();
  beta_rooms(dc, d, rt, rb);
  beta_chat(dc, d, rt, rb);
  // the divider: the gap between the panels; a grip shows on hover and while dragged
  hit(R(kRoomsL + kRoomsW, rt, 12, rb - rt), A_SPLIT, 0);
  if (g_split_drag || is_hot(A_SPLIT, 0)) fill_box(dc, kRoomsL + kRoomsW + 4, (rt + rb) / 2 - 22, 4, 44, 2, P.accent);
}

// ---------------------------------------------------------------- the party (owner 12-04: Invite never opens the game)
// The party is the game's room while the game holds one, else the launcher's own YouGame room (launcher_room.cpp),
// which the launcher opens with no game running. Invites wait in Your party as "Invited" until that player is in.
// The player's name without YouGame's #tag ("ShadowMango#3001" ran out of the party slot, the toast and the Join card)
std::wstring bare_name(const std::wstring& n) { const size_t h = n.find(L'#'); return h != std::wstring::npos && h > 0 ? n.substr(0, h) : n; }
struct PendingInvite { std::wstring name; std::string user; ULONGLONG at = 0; };
std::vector<PendingInvite> g_invites;
launcher::yglobby::GameLobby party_lobby() {
  launcher::yglobby::GameLobby lobby = launcher::yglobby::game_lobby();
  if (lobby.active) return lobby;
  const auto room = launcher::room::current();
  if (room.code.empty()) return lobby;
  lobby.active = true; lobby.capacity = 6; lobby.code = room.code; lobby.short_code = lobby_code::short_code(room.code);
  for (const auto& [id, m] : room.members) {
    launcher::yglobby::GameLobbyMember x; x.name = m.name; x.ready = m.ready; lobby.members.push_back(x);
    if (id == room.host) lobby.host = m.name;
  }
  if (lobby.members.empty()) {   // just opened: you, until YouGame's room answers
    launcher::yglobby::GameLobbyMember me; me.name = launcher::yougame::account().name; lobby.members.push_back(me); lobby.host = me.name;
  }
  return lobby;
}
// The chat line that carries a party invite; a chat window shows it as a Join card.
std::wstring invite_text(const std::string& code) {
  return L"Join my party in Melee Unlocked (party code " + std::wstring(code.begin(), code.end()) + L")";
}
std::string invite_code_in(const std::string& text) {
  const std::string key = "(party code ";
  const size_t at = text.find(key);
  if (at == std::string::npos) return {};
  const size_t end = text.find(')', at + key.size());
  if (end == std::string::npos) return {};
  const std::string code = text.substr(at + key.size(), end - at - key.size());
  return launcher::room::valid_code(code) ? code : std::string();
}
void invite_to_party(const std::string& user, const std::wstring& name) {
  if (user.empty()) return;
  std::string code = launcher::yglobby::game_lobby().active ? launcher::yglobby::game_lobby().code : launcher::room::current().code;
  if (code.empty()) { launcher::room::open(std::string(), 0, false); code = launcher::room::current().code; }   // no game
  if (code.empty()) { toast(L"Couldn't open your party. Sign in to YouGame and try again."); return; }
  bool listed = false;
  for (auto& i : g_invites) if (i.user == user) { i.at = GetTickCount64(); listed = true; }
  if (!listed) g_invites.push_back({name, user, GetTickCount64()});
  launcher::yglobby::dm_send(user, invite_text(code));   // they get it in their chat, with a Join button
  toast(fill(L"Invited {}: they get a Join button in their messages.", bare_name(name)));
}

// ---------------------------------------------------------------- the invite bar (owner 12-07)
// The old lobby's "Match request from X" bar, for the new launcher's invites: a friend's newest party invite in an
// open chat, from the last ten minutes, not answered here and not the party this player is in already, shows across
// the top of the page with Accept (joins their party, as the chat's Join card does) and Decline (hides it). What the
// online list knows of them goes on its second line: their main, rank and build. Their place and ping are not known
// here (nobody is connected before the match).
struct InviteBar { std::string user, code; std::wstring name; int main = -1, rating = -1, build = 0; std::string avatar; };
std::set<std::string> g_invite_answered;   // party codes accepted or declined here
InviteBar g_invite_bar;                    // the one on screen (empty code: none)
long long iso_utc_seconds(const std::string& at) {   // "2026-12-07T08:12:33.123Z" -> Unix seconds, 0 when unreadable
  std::tm t{};
  if (at.size() < 19 || std::sscanf(at.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
  t.tm_year -= 1900; t.tm_mon -= 1;
  return (long long)_mkgmtime(&t);
}
InviteBar find_invite(const launcher::yglobby::Data& d) {
  const launcher::room::State in_room = launcher::room::current();
  const long long now = (long long)std::time(nullptr);
  for (const auto& c : launcher::yglobby::dm_chats()) {
    for (size_t k = c.messages.size(); k-- > 0;) {
      const auto& m = c.messages[k];
      const std::string code = invite_code_in(m.text);
      if (code.empty()) continue;
      if (m.mine || g_invite_answered.count(code) || (in_room.connected && in_room.code == code)) break;
      const long long at = iso_utc_seconds(m.at);
      if (at && now - at > 600) break;
      InviteBar out; out.user = c.user; out.code = code; out.name = bare_name(c.name); out.main = c.main; out.avatar = c.avatar;
      for (const auto& pl : d.players)
        if (_wcsicmp(bare_name(pl.name).c_str(), out.name.c_str()) == 0 || _wcsicmp(pl.code.c_str(), c.code.c_str()) == 0) {
          if (pl.main >= 0) out.main = pl.main;
          out.rating = pl.rating; out.build = pl.build;
          if (out.avatar.empty()) out.avatar = pl.avatar;
          break;
        }
      return out;
    }
  }
  return {};
}
void beta_invite_banner(HDC dc, const launcher::yglobby::Data& d, int W) {
  g_invite_bar = find_invite(d);
  if (g_invite_bar.code.empty()) return;
  const InviteBar& b = g_invite_bar;
  const double l = 216 + 14, w = W * 96.0 / dpi() - 216 - 272 - 28, t = 10, h = 62;
  const COLORREF edge = RGB(0x8B, 0x5C, 0xF6);
  box(dc, l, t, w, h, 9, &P.raised, &edge);
  fill_box(dc, l + 1, t + 6, 4, h - 12, 2, edge);   // the bar's purple left edge, as the old one
  double x = l + 16;
  if (b.main >= 0 || !b.avatar.empty()) { avatar(dc, b.main, x, t + 13, 36, b.avatar, b.name); x += 46; }
  tx(dc, fill(L"Invite from {}", b.name), x, t + 11, g_f13b, RGB(255, 255, 255), w - (x - l) - 200);
  std::wstring detail = L10(L"Join their party");
  if (b.rating >= 0) {
    const int tier = launcher::yglobby::tier_of_rating(b.rating);
    if (tier >= 0 && tier < 6) detail += L" | " + std::wstring(kTierName[tier]);
  }
  detail += L" | " + std::wstring(b.build > 0 && b.build < 4 ? kBuild[b.build] : L"Melee Unlocked");
  tx(dc, detail, x, t + 34, g_f12, P.dim, w - (x - l) - 200);
  outline_button(dc, l + w - 170, t + 17, 74, 28, L"Accept", true, false, A_INV_ACCEPT, 0);
  outline_button(dc, l + w - 88, t + 17, 74, 28, L"Decline", false, false, A_INV_DECLINE, 0);
}
void beta_invite_action(int a) {
  const InviteBar b = g_invite_bar;
  if (b.code.empty()) return;
  g_invite_answered.insert(b.code);
  if (a == A_INV_ACCEPT) { launcher::room::open(b.code, 0, false); toast(fill(L"Joining {}'s party.", b.name)); }
  else toast(fill(L"Declined {}'s invite.", b.name));
}

// A party slot's name, whole: it steps down a size (12, 11.5, 10, 9) before it would cut, and may use the gaps either
// side of its slot (owner 12-06, fix3 joined.png and the Invited slot read "ShadowMan...").
void party_name(HDC dc, const std::wstring& nm, double mx, double y, double sw, int slot, COLORREF colour) {
  const double room = sw + (slot == 0 ? 4 : 8);
  HFONT f = g_f12, made = nullptr;
  if (text_w(dc, f, nm) * 96.0 / dpi() > room - 2) f = g_f11;
  for (double px : {10.0, 9.0})
    if (text_w(dc, f, nm) * 96.0 / dpi() > room - 2) { if (made) DeleteObject(made); made = font(px, FW_NORMAL); f = made; }
  tx(dc, nm, mx - (room - sw) / 2, y, f, colour, room, DT_CENTER);
  if (made) DeleteObject(made);
}

// ---------------------------------------------------------------- PF2: your party on top of the rail
// The party is your room in the game until YouGame's parties are live: the same members the room shows.
double beta_party(HDC dc, const launcher::yglobby::Data& d, double x0, double y) {
  const auto lobby = party_lobby();
  if (!lobby.active) return y;
  auto w = [](const std::string& v) { std::wstring out; const int n = MultiByteToWideChar(CP_UTF8, 0, v.data(), (int)v.size(), nullptr, 0);
    if (n > 0) { out.resize(n); MultiByteToWideChar(CP_UTF8, 0, v.data(), (int)v.size(), out.data(), n); } return out; };
  const double bx = x0, bw = 247, bh = 122;
  box(dc, bx, y, bw, bh, 9, &P.raised, &P.accent);
  mt(dc, L"Your party", bx + 13, y + 12, 18, kOk);
  const int cap = lobby.capacity > 0 ? lobby.capacity : 6;
  tx(dc, std::to_wstring(lobby.members.size()) + L"/" + std::to_wstring(cap), bx + 13 + mw(dc, L"Your party", 18) * 96.0 / dpi() + 6, y + 13, g_f12, P.dim);
  outline_button(dc, bx + bw - 76, y + 9, 64, 24, L"Leave", false, false, A_LEAVE_ROOM, 0);
  double mx = bx + 10; const double my = y + 44;
  const std::string host = lobby.host.empty() ? std::string() : lobby.host;
  int shown = 0;
  // owner 12-06: names fit (they cut to "Shadow..." with room to spare): the slots share the card's width
  const int slots = std::min(4, std::min(3, (int)lobby.members.size()) + (int)g_invites.size() + ((int)lobby.members.size() < cap ? 1 : 0));
  const double sw = std::min(76.0, (bw - 20) / std::max(1, slots));
  for (const auto& m : lobby.members) {
    if (shown == 3) break;
    const std::wstring name = w(m.name);
    int main = -1; std::string pic;   // their main and picture when the online list knows them (you included)
    auto same = [&](const std::wstring& a) { return _wcsicmp(bare_name(a).c_str(), bare_name(name).c_str()) == 0; };
    if (d.me_known && (same(d.me.name) || same(d.me.code))) { main = d.me.main; pic = d.me.avatar; }
    else for (const auto& pl : d.players) if (same(pl.name) || same(pl.code)) { main = pl.main; pic = pl.avatar; break; }
    avatar(dc, main, mx + (sw - 32) / 2, my, 32, pic, name);
    if (!host.empty() && m.name == host) tx(dc, L"★", mx + (sw + 32) / 2 - 4, my - 6, g_f12, kTier[2]);
    party_name(dc, bare_name(name), mx, my + 36, sw, shown, P.text);
    const bool leader = !host.empty() && m.name == host;
    tx(dc, leader ? L"Leader" : lobby.in_match ? L"In a match" : m.ready ? L"Ready" : L"Waiting", mx, my + 52, g_f11, leader || m.ready ? kOk : kAmber, sw, DT_CENTER);
    mx += sw; ++shown;
  }
  // Invited and not in yet (ten minutes at most): a dim slot each, "Invited" under the name
  g_invites.erase(std::remove_if(g_invites.begin(), g_invites.end(), [&](const PendingInvite& i) {
    if (GetTickCount64() - i.at > 600000) return true;
    for (const auto& m : lobby.members) if (_wcsicmp(bare_name(w(m.name)).c_str(), bare_name(i.name).c_str()) == 0) return true;   // in now (names with or without #tag)
    return false; }), g_invites.end());
  // 12-06 (owner's pick: a greyed "Invited" slot with the friend's stock icon and a timer): their icon, greyed by the
  // card's own colour over it, and the minutes left under the name
  for (const auto& inv : g_invites) {
    if (shown == 4) break;
    int main = -1; std::string pic;
    for (const auto& pl : d.players) if (_wcsicmp(pl.name.c_str(), inv.name.c_str()) == 0 || _wcsicmp(pl.code.c_str(), std::wstring(inv.user.begin(), inv.user.end()).c_str()) == 0) { main = pl.main; pic = pl.avatar; break; }
    avatar(dc, main, mx + (sw - 32) / 2, my, 32, pic, inv.name);
    {
      static HDC tint = nullptr;
      if (!tint) { tint = CreateCompatibleDC(nullptr); HBITMAP bm = CreateCompatibleBitmap(GetDC(nullptr), 1, 1); SelectObject(tint, bm); }
      const RECT one{0, 0, 1, 1}; HBRUSH br = CreateSolidBrush(P.raised); FillRect(tint, &one, br); DeleteObject(br);
      const RECT r = R(mx + (sw - 36) / 2, my - 2, 36, 36);
      const BLENDFUNCTION bf{AC_SRC_OVER, 0, 150, 0};
      AlphaBlend(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, tint, 0, 0, 1, 1, bf);
    }
    party_name(dc, bare_name(inv.name), mx, my + 36, sw, shown, P.dim);
    const ULONGLONG left_ms = 600000 - std::min<ULONGLONG>(600000, GetTickCount64() - inv.at);
    wchar_t t[24]; std::swprintf(t, 24, L"Invited %d:%02d", (int)(left_ms / 60000), (int)(left_ms / 1000 % 60));
    tx(dc, t, mx - 4, my + 52, g_f11, kAmber, sw + 8, DT_CENTER);   // 4 px inside the card at the fourth slot (56 apart)
    mx += sw; ++shown;
  }
  if (shown < 4 && (int)lobby.members.size() < cap) {   // Invite: your room's code to paste to a friend (the game's invite opens there)
    open_seat(dc, mx + (sw - 32) / 2, my, 32); tx(dc, L"+", mx + (sw - 32) / 2, my + 6, g_f15, P.accent, 32, DT_CENTER);
    tx(dc, L"Invite", mx, my + 36, g_f12, P.accent, sw, DT_CENTER);
    hit(R(mx + 4, my - 2, sw - 8, 54), A_COPY_ROOM, 0);
  }
  return y + bh + 10;
}

// ---------------------------------------------------------------- Create room (owner 12-05: a full dialog in the launcher)
// "Create room opens a full dialog in the launcher (all lobby options), then launches into the room": the room's own
// settings as LS2 shows them in the game (Privacy, Mode, Stocks, Items), each with arrows; Create room starts the game
// into that room and the host's select takes them as its own (MuHostApi.launch_room_rules). Room limit is the room's
// (4 doors, 6 when seats 5-6 fill), so it is not a choice here.
struct CreateDialog { bool open = false; int privacy = 0, mode = 0, stocks = 4, items = 0; } g_create;   // items: 0 off, 1-5
const wchar_t* const kCrItems[6] = {L"Off", L"Very low", L"Low", L"Medium", L"High", L"Very high"};
void beta_create_open() { g_create.open = true; }
bool beta_create_showing() { return g_create.open; }
void beta_create_step(int row, int dir) {
  if (row == 0) g_create.privacy ^= 1;
  else if (row == 1) g_create.mode ^= 1;
  else if (row == 2) g_create.stocks = std::clamp(g_create.stocks + dir, 1, 99);
  else if (row == 3) g_create.items = (g_create.items + dir + 6) % 6;
  InvalidateRect(g_window, nullptr, FALSE);
}
void beta_create_go() {
  if (launcher::yglobby::repeat_press()) return;
  g_create.open = false;
  launcher::yglobby::set_room_rules_want(g_create.mode, g_create.stocks, g_create.items == 0 ? 0xFF : g_create.items - 1);
  launcher::yglobby::create_room(g_create.privacy == 0);
  toast(L"Starting the game: your room opens with these rules.");
}
void beta_create_dialog(HDC dc, int W, int H) {
  if (!g_create.open) return;
  const double right = W * 96.0 / dpi(), bottom = H * 96.0 / dpi();
  hit(R(0, 0, right, bottom), A_CR_KEEP);   // the page under it takes no clicks while it is open
  const double w = 440, rh = 40, h = 74 + 4 * (rh + 8) + 64, x = 216 + (right - 216 - 300 - w) / 2, y = (bottom - h) / 2;   // the page's middle (sidebar 216, rail 300)
  box(dc, x + 3, y + 4, w, h, 12, &P.shell, nullptr);
  box(dc, x, y, w, h, 12, &P.raised, &P.accent);
  hit(R(x, y, w, h), A_CR_KEEP);
  mt(dc, L"Create room", x + 22, y + 18, 23, RGB(255, 255, 255));
  hline(dc, x + 1, y + 60, w - 2, P.line_strong);
  const wchar_t* names[4] = {L"Privacy", L"Mode", L"Stocks", L"Items"};
  const std::wstring vals[4] = {g_create.privacy ? L"Friends" : L"Public", g_create.mode ? L"Teams" : L"Free-for-all",
                                std::to_wstring(g_create.stocks), kCrItems[g_create.items]};
  for (int r = 0; r < 4; ++r) {
    const double ry = y + 74 + r * (rh + 8);
    box(dc, x + 18, ry, w - 36, rh, 8, &P.page, &P.line_strong);
    tx(dc, names[r], x + 34, ry + (rh - 17) / 2, g_f13b, P.text);
    // the value between its arrows, on the row's right; each arrow is its own button
    const double vx = x + w - 18 - 200;
    for (int dir = 0; dir < 2; ++dir) {
      const double ax = dir ? x + w - 18 - 40 : vx, ay = ry + 4;
      if (is_hot(A_CR_STEP, r * 2 + dir)) fill_box(dc, ax, ay, 32, rh - 8, 6, P.soft_page);
      mt(dc, dir ? L">" : L"<", ax, ay + (rh - 8 - 22) / 2, 22, P.accent, 32, 0, DT_CENTER);
      hit(R(ax, ay, 32, rh - 8), A_CR_STEP, r * 2 + dir);
    }
    tx(dc, vals[r], vx + 32, ry + (rh - 17) / 2, g_f13b, kTier[2], 200 - 32 - 40, DT_CENTER);
  }
  const double by = y + h - 50;
  outline_button(dc, x + w - 18 - 150 - 12 - 96, by, 96, 32, L"Cancel", false, false, A_CR_CANCEL, 0);
  frame_button(dc, x + w - 18 - 150, by, 150, 32, L"Create room", 19, A_CR_GO);
}

// ---------------------------------------------------------------- PF2: the player menu
enum { PMI_INVITE = 1, PMI_MESSAGE, PMI_JOIN, PMI_WATCH, PMI_PROFILE, PMI_REMOVE, PMI_ADD, PMI_ACCEPT };
struct PItem { int id; const wchar_t* label; bool on; bool red; };
std::vector<PItem> pmenu_items(const launcher::yglobby::Player& pl) {
  std::vector<PItem> v;
  v.push_back({PMI_INVITE, L"Invite to party", true, false});
  v.push_back({PMI_MESSAGE, L"Message", !pl.code.empty(), false});
  v.push_back({PMI_JOIN, pl.party.empty() ? L"Join their party (not in one)" : L"Join their party", !pl.party.empty(), false});
  // Watch stays out until YouGame has match watching (owner 12-04: disable what isn't working yet).
  v.push_back({PMI_PROFILE, L"View profile", !pl.code.empty(), false});
  if (pl.link == 1 || (pl.friend_ && pl.link == 0)) v.push_back({PMI_REMOVE,   // 12-06: a listed friend is never offered "Add friend"
    L"Remove friend", !pl.code.empty(), true});
  else if (pl.link == 3) v.push_back({PMI_ACCEPT, L"Accept friend request", true, false});
  else if (pl.link == 0) v.push_back({PMI_ADD, L"Add friend", !pl.code.empty(), false});
  return v;
}
void beta_player_menu(HDC dc, const launcher::yglobby::Data& d, int W, int H) {
  if (g_pmenu < 0 || g_pmenu >= (int)d.players.size()) { g_pmenu = -1; return; }
  const auto& pl = d.players[g_pmenu];
  const auto items = pmenu_items(pl);
  const double mw_ = 184, ih = 31, hh = 50, mh = hh + ih * items.size() + 8;
  const double right = W * 96.0 / dpi(), bottom = H * 96.0 / dpi();
  const double x = std::clamp(g_pmenu_x, 8.0, right - mw_ - 8), y = std::clamp(g_pmenu_y, 8.0, bottom - mh - 8);
  hit(R(0, 0, right, bottom), A_PMENU_CLOSE);   // a click anywhere else closes it (hits later in the list win)
  box(dc, x + 2, y + 3, mw_, mh, 9, &P.shell, nullptr);   // its shadow
  box(dc, x, y, mw_, mh, 9, &P.raised, &P.accent);
  hit(R(x, y, mw_, mh), A_PMENU_KEEP);
  avatar(dc, pl.main, x + 11, y + 11, 26, pl.avatar, pl.name);
  tx(dc, pl.name, x + 44, y + 9, g_f13b, RGB(255, 255, 255), mw_ - 52);
  tx(dc, !pl.party.empty() ? L"In a room" : pl.in_match ? L"In a match" : L"In menus", x + 44, y + 26, g_f12, pl.in_match ? kAmber : kOk);
  hline(dc, x + 1, y + hh - 4, mw_ - 2, P.line_strong);
  double iy = y + hh;
  for (const auto& it : items) {
    if (it.on && is_hot(A_PMENU_ITEM, it.id)) fill_box(dc, x + 4, iy, mw_ - 8, ih, 5, P.soft_page);
    tx(dc, it.label, x + 13, iy + 7, g_f13, !it.on ? P.dim : it.red ? RGB(0xFF, 0x6B, 0x6B) : P.text);
    if (it.on) hit(R(x + 4, iy, mw_ - 8, ih), A_PMENU_ITEM, it.id);
    iy += ih;
  }
}
void beta_player_action(int id) {
  const auto d = launcher::yglobby::current();
  if (g_pmenu < 0 || g_pmenu >= (int)d.players.size()) { g_pmenu = -1; return; }
  const auto pl = d.players[g_pmenu]; g_pmenu = -1;
  const std::string user(pl.code.begin(), pl.code.end());
  const std::wstring page = L"https://yougame.co/u/" + std::wstring(user.begin(), user.end());
  switch (id) {
    case PMI_INVITE: invite_to_party(user, pl.name); InvalidateRect(g_window, nullptr, FALSE); return;   // owner 12-04: never opens the game
    case PMI_MESSAGE: launcher::yglobby::dm_open(user, pl.name, pl.code, pl.main, pl.avatar); InvalidateRect(g_window, nullptr, FALSE); return;   // owner 12-04: a chat window, YouGame's messages
    case PMI_PROFILE: ShellExecuteW(nullptr, L"open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL); return;
    case PMI_REMOVE: ShellExecuteW(nullptr, L"open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL); toast(fill(L"Remove {} on their YouGame page.", pl.name)); return;
    case PMI_JOIN: if (!pl.party.empty() && !launcher::yglobby::repeat_press()) { launcher::yglobby::join(pl.party); toast(L"Starting the game: you go into their room."); } return;
    case PMI_WATCH: toast(L"Watching in the game needs YouGame's match list and watch tickets. Not out yet."); return;
    case PMI_ADD: case PMI_ACCEPT:
      launcher::yglobby::friend_action(user, id == PMI_ACCEPT, [](const std::wstring& say) { if (g_window) PostMessageW(g_window, WM_APP + 3, 0, (LPARAM)new std::wstring(say)); });
      return;
  }
}


// ---------------------------------------------------------------- colour text (owner 12-04: emoji in every chat)
// GDI draws emoji in black and white; DirectWrite through a Direct2D target bound to the page's DC draws them in
// colour (the system's emoji font, as the game's chat does). Text runs and :fox: fighter codes are laid out here.
namespace ctext {
// :walter: and :bailey: (launcher.rc 301, 302), decoded once by GDI+ and drawn with their transparency.
Gdiplus::Bitmap* emote_bitmap(int which) {
  static Gdiplus::Bitmap* cache[2] = {nullptr, nullptr};
  static bool tried[2] = {false, false};
  if (which < 0 || which > 1) return nullptr;
  if (!tried[which]) {
    tried[which] = true;
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(301 + which), MAKEINTRESOURCEW(10));
    HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr;
    const void* data = g ? LockResource(g) : nullptr;
    if (data) if (IStream* st = SHCreateMemStream((const BYTE*)data, SizeofResource(nullptr, r))) {
      cache[which] = Gdiplus::Bitmap::FromStream(st); st->Release();
      if (cache[which] && cache[which]->GetLastStatus() != Gdiplus::Ok) { delete cache[which]; cache[which] = nullptr; }
    }
  }
  return cache[which];
}
void draw_emote(HDC dc, int which, int x, int y, int px) {
  Gdiplus::Bitmap* b = emote_bitmap(which);
  if (!b) return;
  Gdiplus::Graphics g(dc);
  g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
  g.DrawImage(b, x, y, px, px);
}
ID2D1Factory* g_d2d = nullptr;
IDWriteFactory* g_dw = nullptr;
ID2D1DCRenderTarget* g_rt = nullptr;
bool ready() {
  static bool tried = false;
  if (tried) return g_rt != nullptr;
  tried = true;
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2d))) return false;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_dw)))) return false;
  const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
  if (FAILED(g_d2d->CreateDCRenderTarget(&props, &g_rt))) g_rt = nullptr;
  return g_rt != nullptr;
}
IDWriteTextLayout* layout(const std::wstring& s, float px, float maxw, bool bold) {
  if (!ready()) return nullptr;
  IDWriteTextFormat* fmt = nullptr;
  if (FAILED(g_dw->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"", &fmt))) return nullptr;
  IDWriteTextLayout* l = nullptr;
  g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), fmt, maxw, 10000.0f, &l);
  fmt->Release();
  return l;
}
// Pixel size of s (px: the font's em in pixels), wrapped at maxw pixels.
bool measure(const std::wstring& s, float px, float maxw, float* w, float* h) {
  IDWriteTextLayout* l = layout(s, px, maxw, false);
  if (!l) return false;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  l->Release();
  *w = m.widthIncludingTrailingWhitespace; *h = m.height;
  return true;
}
// s at (x, y) pixels in c, emoji in their own colours.
bool draw(HDC dc, const std::wstring& s, float x, float y, float px, float maxw, COLORREF c, bool bold = false) {
  IDWriteTextLayout* l = layout(s, px, maxw, bold);
  if (!l) return false;
  RECT whole{0, 0, GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES)};
  BITMAP bmp{};
  if (HGDIOBJ cur = GetCurrentObject(dc, OBJ_BITMAP); cur && GetObject(cur, sizeof bmp, &bmp)) whole = RECT{0, 0, bmp.bmWidth, bmp.bmHeight};
  bool ok = false;
  if (SUCCEEDED(g_rt->BindDC(dc, &whole))) {
    g_rt->BeginDraw();
    ID2D1SolidColorBrush* b = nullptr;
    g_rt->CreateSolidColorBrush(D2D1::ColorF(GetRValue(c) / 255.0f, GetGValue(c) / 255.0f, GetBValue(c) / 255.0f), &b);
    if (b) { g_rt->DrawTextLayout(D2D1::Point2F(x, y), l, b, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT); b->Release(); }
    ok = SUCCEEDED(g_rt->EndDraw());
  }
  l->Release();
  return ok;
}
std::wstring wide8(const std::string& v) {
  std::wstring out; const int n = MultiByteToWideChar(CP_UTF8, 0, v.data(), (int)v.size(), nullptr, 0);
  if (n > 0) { out.resize(n); MultiByteToWideChar(CP_UTF8, 0, v.data(), (int)v.size(), out.data(), n); }
  return out;
}
// A chat line in pieces: text (with emoji) and fighter icons (:fox:, the game's codes, chat_wire.h).
struct Piece { std::wstring text; int fighter = -1; int emote = -1; float w = 0, h = 0; };   // emote 0 Walter, 1 Bailey
std::vector<Piece> pieces(const std::string& utf8) {
  std::vector<Piece> out;
  std::string run;
  for (size_t i = 0; i < utf8.size();) {
    if (utf8.compare(i, 8, ":walter:") == 0 || utf8.compare(i, 8, ":bailey:") == 0) {
      if (!run.empty()) { Piece p; p.text = wide8(run); out.push_back(p); run.clear(); }
      Piece p; p.emote = utf8.compare(i, 8, ":walter:") == 0 ? 0 : 1; out.push_back(p); i += 8; continue;
    }
    size_t len = 0;
    const int f = chat::wire::icon_at(utf8, i, &len);
    if (f >= 0) {
      if (!run.empty()) { Piece p; p.text = wide8(run); out.push_back(p); run.clear(); }
      Piece p; p.fighter = f; out.push_back(p); i += len; continue;
    }
    run += utf8[i++];
  }
  if (!run.empty()) { Piece p; p.text = wide8(run); out.push_back(p); }
  return out;
}
// Size of a line laid out at maxw (icons are 1.35 em squares inline; text wraps by words).
struct Laid { float w = 0, h = 0; std::vector<std::pair<Piece, std::pair<float, float>>> at; };
Laid lay(const std::string& utf8, float px, float maxw) {
  Laid out;
  const float icon = px * 1.35f, line_h = px * 1.45f;
  float x = 0, y = 0, row_h = line_h;
  auto place = [&](const Piece& p, float w, float h) {
    if (x > 0 && x + w > maxw) { y += row_h; x = 0; row_h = line_h; }
    out.at.push_back({p, {x, y}}); x += w; row_h = std::max(row_h, h); out.w = std::max(out.w, x);
  };
  for (const Piece& p : pieces(utf8)) {
    if (p.fighter >= 0 || p.emote >= 0) { place(p, icon + 2, icon); continue; }
    // words, so a long line wraps
    size_t a = 0;
    while (a < p.text.size()) {
      size_t b = p.text.find(L' ', a);
      b = b == std::wstring::npos ? p.text.size() : b + 1;
      Piece w; w.text = p.text.substr(a, b - a);
      float ww = 0, hh = 0;
      if (!measure(w.text, px, 10000.0f, &ww, &hh)) { ww = px * 0.55f * (float)w.text.size(); hh = line_h; }
      if (ww > maxw) {   // a very long word: its own wrapped block
        float bw = 0, bh = 0; measure(w.text, px, maxw, &bw, &bh);
        if (x > 0) { y += row_h; x = 0; row_h = line_h; }
        w.w = maxw; out.at.push_back({w, {0, y}}); y += bh; out.w = std::max(out.w, bw); x = 0; row_h = line_h; a = b; continue;
      }
      place(w, ww, hh);
      a = b;
    }
  }
  out.h = y + row_h;
  return out;
}
void draw_laid(HDC dc, const Laid& l, float x0, float y0, float px, COLORREF c) {
  const float icon = px * 1.35f;
  for (const auto& [p, xy] : l.at) {
    if (p.emote >= 0) draw_emote(dc, p.emote, (int)(x0 + xy.first), (int)(y0 + xy.second - px * 0.1f), (int)icon);
    else if (p.fighter >= 0) launcher::yglobby::draw_stock(dc, p.fighter, (int)(x0 + xy.first), (int)(y0 + xy.second - px * 0.1f), (int)icon);
    else draw(dc, p.text, x0 + xy.first, y0 + xy.second, px, p.w > 0 ? p.w : 10000.0f, c);
  }
}
}  // namespace ctext

// ---------------------------------------------------------------- the emoji and fighter picker
// One round button at the right end of every Message box; a panel above it: emoji on top, the 26 fighters' stock
// icons under them (their :code:, drawn as icons in every chat, the game's included).
const wchar_t* const kPickEmoji[] = {L"\U0001F602", L"\U0001F923", L"\U0001F62D", L"\U0001F605", L"\U0001F60E", L"\U0001F525",
                                     L"\U0001F44D", L"\U0001F44E", L"\U0001F44F", L"\U0001F64F", L"\U0001F480", L"\U0001F621",
                                     L"\U0001F62E", L"\U0001F914", L"\U0001F60F", L"\U0001F634", L"❤️", L"\U0001F4AF",
                                     L"\U0001F389", L"\U0001F440", L"\U0001F633", L"\U0001F91D", L"\U0001F624", L"\U0001F9C2"};
bool g_pick_open = false;
double g_pick_x = 0, g_pick_y = 0;   // the button the panel opens over (mockup units)
void picker_button(HDC dc, double x, double y) {
  const bool hot = is_hot(A_DM_PICK, 0) || g_pick_open;
  if (hot) fill_box(dc, x, y, 24, 24, 12, P.raised);
  ctext::draw(dc, L"\U0001F642", (float)X(x + 4), (float)X(y + 3), (float)X(15), 1000.0f, P.dim);
  hit(R(x, y, 24, 24), A_DM_PICK, 0);
  g_pick_x = x; g_pick_y = y;
}
void picker_panel(HDC dc) {
  if (!g_pick_open) return;
  const double cell = 30, pw = 8 * cell + 16, ph = 3 * cell + 4 * cell + 40 + cell + 16;
  const double x = std::max(8.0, g_pick_x + 24 - pw);
  double y = g_pick_y - ph - 8;
  box(dc, x + 2, y + 3, pw, ph, 10, &P.shell, nullptr);
  box(dc, x, y, pw, ph, 10, &P.raised, &P.accent);
  hit(R(x, y, pw, ph), A_DM_PICK_KEEP, 0);
  tx(dc, L"Melee Unlocked", x + 10, y + 6, g_f11, P.dim);   // Walter and Bailey (owner 12-04)
  for (int i = 0; i < 2; ++i) {
    const double cx = x + 8 + i * cell, cy = y + 22;
    if (is_hot(A_DM_PICK_ITEM, 200 + i)) fill_box(dc, cx, cy, cell - 2, cell - 2, 6, P.soft_page);
    ctext::draw_emote(dc, i, X(cx + 2), X(cy + 2), X(24));
    hit(R(cx, cy, cell - 2, cell - 2), A_DM_PICK_ITEM, 200 + i);
  }
  y += cell + 16;
  tx(dc, L"Emoji", x + 10, y + 6, g_f11, P.dim);
  for (int i = 0; i < 24; ++i) {
    const double cx = x + 8 + (i % 8) * cell, cy = y + 22 + (i / 8) * cell;
    if (is_hot(A_DM_PICK_ITEM, i)) fill_box(dc, cx, cy, cell - 2, cell - 2, 6, P.soft_page);
    ctext::draw(dc, kPickEmoji[i], (float)X(cx + 5), (float)X(cy + 4), (float)X(17), 1000.0f, RGB(255, 255, 255));
    hit(R(cx, cy, cell - 2, cell - 2), A_DM_PICK_ITEM, i);
  }
  const double fy = y + 22 + 3 * cell + 4;
  tx(dc, L"Fighters", x + 10, fy - 2, g_f11, P.dim);
  const auto& codes = chat::wire::icon_codes();
  for (int i = 0; i < (int)codes.size(); ++i) {
    const double cx = x + 8 + (i % 8) * cell, cy = fy + 14 + (i / 8) * cell;
    if (is_hot(A_DM_PICK_ITEM, 100 + i)) fill_box(dc, cx, cy, cell - 2, cell - 2, 6, P.soft_page);
    launcher::yglobby::draw_stock(dc, codes[i].character, X(cx + 3), X(cy + 3), X(22));
    hit(R(cx, cy, cell - 2, cell - 2), A_DM_PICK_ITEM, 100 + i);
  }
}
void picker_insert(int item) {
  std::wstring add;
  if (item == 200) add = L":walter:";
  else if (item == 201) add = L":bailey:";
  else if (item >= 0 && item < 24) add = kPickEmoji[item];
  else if (item >= 100 && item - 100 < (int)chat::wire::icon_codes().size()) {
    const std::string code = std::string(":") + chat::wire::icon_codes()[item - 100].code + ":";
    add = std::wstring(code.begin(), code.end());
  }
  if (add.empty() || !g_dm_edit) return;
  SendMessageW(g_dm_edit, EM_REPLACESEL, TRUE, (LPARAM)add.c_str());
  SetFocus(g_dm_edit);
}

// ---------------------------------------------------------------- Messages (owner 12-04, Brawl Online's chat windows)
// Default: Facebook-style windows docked along the bottom of the page, one per chat, each above its tab (name, code,
// unread count, X); grey bubbles for them on the left, purple ones for you on the right, a Message box at the bottom.
// Option (owner: "the small window bottom right"): the same chats as tabs in a panel at the bottom of the rail (PF13).
// YouGame's own direct messages (launcher_yglobby dm_*); nothing is kept on disk.
std::vector<std::string> g_dm_users;   // the tab index each click names, rebuilt every paint
std::string g_dm_focus;                // the chat the Message box writes to
std::vector<std::string> g_dm_join_codes;   // the party codes of the Join cards drawn, by button
std::map<std::string, std::pair<double, double>> g_dm_off;   // a dragged window's offset from its place (mockup units)
std::string g_dm_drag; POINT g_dm_drag_at{};                  // the window being dragged, the pointer when it started
constexpr COLORREF kDmThem = RGB(0x3B, 0x38, 0x46), kDmMine = RGB(0x55, 0x40, 0x7E), kDmWin = RGB(0x1E, 0x1B, 0x2A);

// The bubbles of one chat from the bottom up inside (x, top)..(x + w, bottom), in mockup units.
void dm_bubbles(HDC dc, const launcher::yglobby::DmChat& c, double x, double top, double w, double bottom) {
  HGDIOBJ old = SelectObject(dc, g_f13);
  SetBkMode(dc, TRANSPARENT);
  double y = bottom;
  const double maxw = w * 0.74;
  if (!c.note.empty() || c.messages.empty()) {
    RECT r = R(x + 10, top + 14, w - 20, 80);
    SetTextColor(dc, P.dim);
    const std::wstring s = !c.note.empty() ? c.note : c.loading ? L10(L"Loading messages...") : fill(L"Say hi to {}.", c.name);
    DrawTextW(dc, s.c_str(), -1, &r, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    if (!c.note.empty() && c.messages.empty()) { SelectObject(dc, old); return; }
  }
  // Owner 12-06 (fix3 joined.png): the same invite sent again shows once (the newest); the party this player is in
  // reads Joined, an older invite (a party since left or replaced) reads Expired; only the newest one offers Join.
  std::set<std::string> cards_seen;
  bool newest_card = true;
  const launcher::room::State in_room = launcher::room::current();
  for (size_t k = c.messages.size(); k-- > 0;) {
    const auto& m = c.messages[k];
    std::wstring t;
    { const int n = MultiByteToWideChar(CP_UTF8, 0, m.text.data(), (int)m.text.size(), nullptr, 0);
      if (n > 0) { t.resize(n); MultiByteToWideChar(CP_UTF8, 0, m.text.data(), (int)m.text.size(), t.data(), n); } }
    if (const std::string code = invite_code_in(m.text); !code.empty()) {   // a party invite: a card with Join
      if (!cards_seen.insert(code).second) continue;   // a duplicate of a newer card
      const bool joined = in_room.connected && in_room.code == code;
      const bool expired = !joined && !newest_card;
      newest_card = false;
      const double ch = 58, cw = w - 16;
      y -= ch + 6;
      if (y < top) break;
      box(dc, x + 8, y, cw, ch, 9, &P.raised, &P.accent);
      tx(dc, m.mine ? L10(L"You invited them to your party") : fill(L"{} invited you to their party", bare_name(c.name)), x + 18, y + 8, g_f13b, RGB(255, 255, 255), cw - 20);
      tx(dc, L10(L"Melee Unlocked") + L" \u00B7 " + std::wstring(1, L'#') + [&] { const std::string sc = lobby_code::short_code(code); return std::wstring(sc.begin(), sc.end()); }(), x + 18, y + 30, g_f12, P.dim, cw - 100);
      if (!m.mine && (joined || expired)) {
        tx(dc, joined ? L10(L"Joined") : L10(L"Expired"), x + 8 + cw - 76, y + 30, g_f12, joined ? P.accent : P.dim, 64);
      } else if (!m.mine) {
        g_dm_join_codes.push_back(code);
        outline_button(dc, x + 8 + cw - 76, y + 26, 64, 24, L"Join", true, false, A_DM_JOIN, (int)g_dm_join_codes.size() - 1);
      }
      continue;
    }
    const float px = (float)X(13);
    const ctext::Laid laid = ctext::lay(m.text, px, (float)X(maxw - 18));
    const double tw = laid.w * 96.0 / dpi(), th = laid.h * 96.0 / dpi();
    const double bw = tw + 18, bh = th + 10;
    y -= bh + 6;
    if (y < top) break;
    const double bx = m.mine ? x + w - 8 - bw : x + 8;
    fill_box(dc, bx, y, bw, bh, 9, m.mine ? kDmMine : kDmThem);
    ctext::draw_laid(dc, laid, (float)X(bx + 9), (float)X(y + 5), px, RGB(255, 255, 255));
  }
  SelectObject(dc, old);
}

// The Message box of the focused chat (the one EDIT; Enter sends).
void dm_input(HDC dc, double x, double y, double w, bool focus) {
  box(dc, x, y, w, 30, 7, &P.page, focus ? &P.accent : &P.line_strong);
  if (focus) picker_button(dc, x + w - 27, y + 3);   // emoji and fighters (owner 12-04)
  // owner 12-05: the box froze on screen while its window was dragged: the Windows box hides during a drag (the
  // drawn placeholder shows) and comes back, repainted, where the window lands.
  if (focus && g_dm_edit && !g_dm_drag.empty()) { if (IsWindowVisible(g_dm_edit)) ShowWindow(g_dm_edit, SW_HIDE); tx(dc, L10(L"Message"), x + 10, y + 7, g_f13, P.dim); return; }
  if (focus && g_dm_edit) {
    place_edit(g_dm_edit, RECT{X(x + 10), X(y + 7), X(x + w - 32), X(y + 7) + X(17)});
    SendMessageW(g_dm_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L10(L"Message").c_str());
  } else tx(dc, L10(L"Message"), x + 10, y + 7, g_f13, P.dim);
}

const launcher::yglobby::Player* dm_player(const launcher::yglobby::Data& d, const std::string& user) {
  for (const auto& p : d.players) {
    std::string u; for (wchar_t ch : p.code) u += ch < 128 ? (char)ch : '?';
    if (_stricmp(u.c_str(), user.c_str()) == 0) return &p;
  }
  return nullptr;
}

// The x span the docked chat windows and tabs cover on the bottom edge (Facebook style), as beta_dms lays them out;
// false when there are none there (none open, or the rail's panel style).
bool beta_dm_span(double* left, double* right) {
  const auto chats = launcher::yglobby::dm_chats();
  if (chats.empty() || launcher::yglobby::dm_style() != 0) return false;
  if (std::none_of(chats.begin(), chats.end(), [](const auto& c) { return c.expanded; })) return false;   // folded tabs sit above the bar
  double right_edge = kChatL - 10, l = right_edge;
  for (const auto& c : chats) {
    double w = c.expanded ? 300 : 220;
    if (!c.expanded && right_edge - w < 236) w = right_edge - 236;   // as beta_dms: a narrower tab
    if ((!c.expanded && w < 110) || right_edge - w < 236) break;
    l = right_edge - w; right_edge = l - 10;
  }
  if (l >= kChatL - 10) return false;
  *left = l; *right = kChatL - 10;
  return true;
}

void beta_dms(HDC dc, const launcher::yglobby::Data& d, int W, int H) {
  const auto chats = launcher::yglobby::dm_chats();
  g_dm_users.clear();
  g_dm_join_codes.clear();
  bool edit_used = false;
  if (chats.empty()) { if (g_dm_edit && IsWindowVisible(g_dm_edit)) ShowWindow(g_dm_edit, SW_HIDE); return; }
  // The focused chat: the one asked for, else the newest open one.
  bool focus_ok = false;
  for (const auto& c : chats) if (c.user == g_dm_focus && (c.expanded || launcher::yglobby::dm_style() == 1)) focus_ok = true;
  if (!focus_ok) { g_dm_focus.clear(); for (const auto& c : chats) if (c.expanded) g_dm_focus = c.user; }
  if (g_dm_focus.empty() && launcher::yglobby::dm_style() == 1) g_dm_focus = chats.back().user;
  const double right = W * 96.0 / dpi(), bottom = H * 96.0 / dpi();
  if (launcher::yglobby::dm_style() == 0) {
    // ---- Facebook style (owner 12-04): each open chat a window whose bottom lines up with the Chat panel's, opening
    // right next to it (to its left, the next ones further left); a folded chat is a tab on that same bottom line.
    // A window's header drags it anywhere on the page (kept while the launcher runs).
    const double win_w = 300, win_h = 340, tab_w = 220, tab_h = 30, gap = 10;
    const double base = bottom;   // owner 12-05 (4th time): open chats sit on the launcher's very bottom edge, as Messenger's
    double right_edge = kChatL - gap;
    for (size_t i = 0; i < chats.size(); ++i) {
      const auto& c = chats[i];
      double w = c.expanded ? win_w : tab_w;
      // owner 12-05: a folded chat never goes missing beside an open window: its tab narrows to the room left (110 at least)
      if (!c.expanded && right_edge - w < 236) w = right_edge - 236;
      if ((!c.expanded && w < 110) || right_edge - w < 236) break;   // never under the sidebar
      g_dm_users.push_back(c.user);
      const int idx = (int)g_dm_users.size() - 1;
      const auto* pl = dm_player(d, c.user);
      double x = right_edge - w;
      right_edge = x - gap;
      if (!c.expanded) {
        // owner 12-06: folded chats sit just above the status bar, never over it (it cut "YouGame RETR#.." and the box)
        const double ty = bottom - tab_h - (g_cb.status ? 48 : 0);
        const double tw = w, name_room = std::min(100.0, tw - 22 - (c.unread > 0 ? 54 : 32));
        box(dc, x, ty, tw, tab_h, 7, &kDmWin, &P.line_strong);
        dot(dc, x + 12, ty + 15, 7, pl ? kOk : P.dim);
        tx(dc, c.name, x + 22, ty + 7, g_f13b, RGB(255, 255, 255), name_room);
        if (!c.code.empty() && tw >= 200) tx(dc, c.code, x + 22 + std::min(100.0, text_w(dc, g_f13b, c.name) * 96.0 / dpi()) + 6, ty + 8, g_f12, P.dim, 60);
        if (c.unread > 0) { dot(dc, x + tw - 40, ty + 15, 17, RGB(0xE5, 0x3E, 0x3E)); tx(dc, std::to_wstring(std::min(c.unread, 9)), x + tw - 49, ty + 7, g_f12, RGB(255, 255, 255), 18, DT_CENTER); }
        tx(dc, L"×", x + tw - 22, ty + 4, g_f15, P.dim);
        hit(R(x, ty, tw - 28, tab_h), A_DM_TAB, idx);
        hit(R(x + tw - 28, ty, 28, tab_h), A_DM_CLOSE, idx);
        continue;
      }
      double wy = base - win_h;
      if (auto off = g_dm_off.find(c.user); off != g_dm_off.end()) {   // dragged
        x = std::clamp(x + off->second.first, 236.0, right - 280 - win_w);
        wy = std::clamp(wy + off->second.second, 0.0, bottom - win_h);
      }
      box(dc, x + 2, wy + 3, win_w, win_h, 10, &P.shell, nullptr);   // shadow
      box(dc, x, wy, win_w, win_h, 10, &kDmWin, &P.line_strong);
      hit(R(x, wy, win_w, win_h), A_DM_FOCUS, idx);
      hit(R(x, wy, win_w, 40), A_DM_DRAG, idx);   // the header drags (its buttons, hit later, win)
      avatar(dc, pl ? pl->main : c.main, x + 10, wy + 8, 24, pl ? pl->avatar : c.avatar, c.name);
      tx(dc, c.name, x + 42, wy + 11, g_f13b, RGB(255, 255, 255), 120);
      if (!c.code.empty()) tx(dc, c.code, x + 42 + std::min(120.0, text_w(dc, g_f13b, c.name) * 96.0 / dpi()) + 6, wy + 12, g_f12, P.dim, 80);
      double hx = x + win_w - 30;
      tx(dc, L"×", hx + 8, wy + 7, g_f15, P.dim); hit(R(hx, wy + 4, 26, 26), A_DM_CLOSE, idx);     // close
      hx -= 26;
      tx(dc, L"−", hx + 8, wy + 8, g_f15, P.dim); hit(R(hx, wy + 4, 26, 26), A_DM_TAB, idx);       // fold
      hx -= 26;
      tx(dc, L"⇥", hx + 6, wy + 9, g_f13, P.dim); hit(R(hx, wy + 4, 26, 26), A_DM_STYLE, 1);      // to the rail's tabs
      if (pl && pl->link == 0) {
        hx -= 56;
        fill_box(dc, hx, wy + 8, 52, 22, 11, P.raised); tx(dc, L"+ Add", hx + 9, wy + 11, g_f12, RGB(255, 255, 255));
        hit(R(hx, wy + 8, 52, 22), A_DM_ADD, idx);
      }
      hline(dc, x + 1, wy + 40, win_w - 2, P.line_strong);
      const bool focus = c.user == g_dm_focus;
      dm_bubbles(dc, c, x, wy + 44, win_w, wy + win_h - 46);
      dm_input(dc, x + 8, wy + win_h - 40, win_w - 16, focus);
      if (focus) edit_used = true;
    }
  } else {
    // ---- the rail's panel (PF13): Party-less tabs of the chats, the focused one's messages and its Message box
    const double L0 = right - 272, px = L0 + 13, pw = 247, ph = 232, py = bottom - ph - 10;
    box(dc, px, py, pw, ph, 9, &kDmWin, &P.accent);
    double tx0 = px + 10;
    for (size_t i = 0; i < chats.size(); ++i) {
      const auto& c = chats[i];
      g_dm_users.push_back(c.user);
      const int idx = (int)g_dm_users.size() - 1;
      const double w = std::min(c.unread > 0 ? 104.0 : 84.0, text_w(dc, g_f13, c.name) * 96.0 / dpi() + (c.unread > 0 ? 30 : 16));
      if (tx0 + w > px + pw - 30) break;
      const bool on = c.user == g_dm_focus;
      if (on) fill_box(dc, tx0, py + 7, w, 24, 12, P.accent);
      tx(dc, c.name, tx0 + 8, py + 10, g_f13, on ? RGB(255, 255, 255) : P.dim, w - (c.unread > 0 ? 24 : 12));
      if (c.unread > 0) { dot(dc, tx0 + w - 11, py + 19, 15, RGB(0xE5, 0x3E, 0x3E)); tx(dc, std::to_wstring(std::min(c.unread, 9)), tx0 + w - 19, py + 12, g_f11, RGB(255, 255, 255), 16, DT_CENTER); }
      hit(R(tx0, py + 5, w, 28), A_DM_FOCUS, idx);
      tx0 += w + 4;
    }
    tx(dc, L"⇱", px + pw - 24, py + 10, g_f13, P.dim); hit(R(px + pw - 30, py + 4, 28, 28), A_DM_STYLE, 0);   // back to windows
    hline(dc, px + 1, py + 37, pw - 2, P.line_strong);
    for (const auto& c : chats) if (c.user == g_dm_focus) {
      dm_bubbles(dc, c, px, py + 40, pw, py + ph - 44);
      dm_input(dc, px + 8, py + ph - 38, pw - 16, true);
      edit_used = true;
    }
  }
  if (!edit_used && g_dm_edit && IsWindowVisible(g_dm_edit)) ShowWindow(g_dm_edit, SW_HIDE);
  if (!edit_used) g_pick_open = false;
  { static bool once = false;   // test runs only: MELEE_LAUNCHER_TEST_DM_PICK=1 shows the picker open for a capture
    if (!once && edit_used && std::getenv("MELEE_LAUNCHER_TEST") && std::getenv("MELEE_LAUNCHER_TEST_DM_PICK")) { once = true; g_pick_open = true; } }
  { static bool typed = false;   // test runs only: MELEE_LAUNCHER_TEST_DM_TYPED=1 puts a line with emoji in the Message box
    if (!typed && edit_used && g_dm_edit && std::getenv("MELEE_LAUNCHER_TEST") && std::getenv("MELEE_LAUNCHER_TEST_DM_TYPED")) { typed = true; SetWindowTextW(g_dm_edit, L"gg 😂🔥 :fox:"); } }
  picker_panel(dc);
}

void beta_dm_action(int a, int arg) {
  const std::string user = arg >= 0 && arg < (int)g_dm_users.size() ? g_dm_users[arg] : std::string();
  if (a != A_DM_PICK && a != A_DM_PICK_ITEM && a != A_DM_PICK_KEEP) g_pick_open = false;   // a click elsewhere closes it
  switch (a) {
    case A_DM_PICK: g_pick_open = !g_pick_open; return;
    case A_DM_PICK_KEEP: return;
    case A_DM_PICK_ITEM: picker_insert(arg); return;
    case A_SPLIT: g_split_drag = true; SetCapture(g_window); return;
    case A_CR_KEEP: return;
    case A_CR_STEP: beta_create_step(arg / 2, arg % 2 ? 1 : -1); return;
    case A_CR_CANCEL: g_create.open = false; return;
    case A_CR_GO: beta_create_go(); return;
    case A_DM_DRAG:
      if (!user.empty()) { g_dm_drag = user; GetCursorPos(&g_dm_drag_at); g_dm_focus = user; SetCapture(g_window); }
      return;
    case A_DM_JOIN:
      if (arg >= 0 && arg < (int)g_dm_join_codes.size()) { launcher::room::open(g_dm_join_codes[arg], 0, false); toast(L"Joining their party."); }
      return;
    case A_DM_TAB: if (!user.empty()) { launcher::yglobby::dm_toggle(user); g_dm_focus = user; } break;
    case A_DM_FOCUS: if (!user.empty()) { g_dm_focus = user; if (g_dm_edit) SetFocus(g_dm_edit); } break;
    case A_DM_CLOSE: if (!user.empty()) launcher::yglobby::dm_close(user); break;
    case A_DM_STYLE: launcher::yglobby::set_dm_style(arg); launcher::yglobby::settings_changed(); break;
    case A_DM_ADD:
      if (!user.empty())
        launcher::yglobby::friend_action(user, false, [](const std::wstring& say) { if (g_window) PostMessageW(g_window, WM_APP + 3, 0, (LPARAM)new std::wstring(say)); });
      break;
    case A_DM_SEND: {
      if (!g_dm_edit || g_dm_focus.empty()) break;
      wchar_t b[2048] = {};
      GetWindowTextW(g_dm_edit, b, 2047);
      std::wstring t = b;
      while (!t.empty() && iswspace(t.back())) t.pop_back();
      if (t.empty()) break;
      launcher::yglobby::dm_send(g_dm_focus, t);
      SetWindowTextW(g_dm_edit, L"");
      break;
    }
  }
}
