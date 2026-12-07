// Chat on screen (chat_overlay.h). Every word is set in Melee's own menu font (practice_menu::text, read
// from the player's disc), the plates are the select's own (the door's name plate, the navy frames),
// the fighter icons are the disc's stock icons and emoji come from the system's colour emoji font.
// Nothing here has a window of its own: it is drawn on the foreground list like the game's HUD.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "chat_overlay.h"

#include "chat.h"
#include "practice_menu.h"
#include "user_texture.h"
#include "../host/cosmetic_mods.h"
#include "../host/host.h"
#include "../host/lobby_beta.h"
#include "../host/test_env.h"
#include "../host/voice.h"
#include "yougame_link.h"

#include "imgui.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <wincodec.h>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#endif

namespace chat_overlay {
namespace {

namespace wire = chat::wire;

// ---------------------------------------------------------------- colours
constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kGrey = IM_COL32(158, 166, 184, 255);
constexpr ImU32 kHint = IM_COL32(217, 220, 227, 255);
constexpr ImU32 kGold = IM_COL32(248, 216, 28, 255);
constexpr ImU32 kNote = IM_COL32(184, 191, 204, 255);
// Owner 12-06: the chat looks as his picks (N1, N2, N3, NK4, PB3) for every player, not only with the lobby beta.
constexpr bool picks() { return true; }
// The plate's channel tags, measured on N1 (1920 x 1150): [Party] green, [Team] blue, a DM's [<name>] purple, [All]
// white; [Public] (YouGame's public chat, after the picks) gold, in the same style.
constexpr ImU32 kTagParty = IM_COL32(122, 226, 122, 255);
constexpr ImU32 kTagTeam = IM_COL32(92, 202, 250, 255);
constexpr ImU32 kTagDm = IM_COL32(242, 146, 250, 255);
constexpr ImU32 kTagAll = IM_COL32(250, 250, 250, 255);
constexpr ImU32 kTagPublic = IM_COL32(250, 206, 96, 255);
ImU32 port_colour(int c) {
  switch (c) {   // red and blue as N1 draws them (hero#1, Peer)
    case 0: return IM_COL32(250, 106, 106, 255);
    case 1: return IM_COL32(122, 162, 250, 255);
    case 2: return IM_COL32(255, 210, 58, 255);
    case 3: return IM_COL32(79, 208, 103, 255);
    default: return IM_COL32(201, 207, 220, 255);
  }
}
ImU32 team_tint(int c) {
  switch (c) {
    case 0: return IM_COL32(255, 138, 128, 255);
    case 1: return IM_COL32(156, 184, 255, 255);
    case 3: return IM_COL32(143, 227, 157, 255);
    default: return IM_COL32(255, 210, 58, 255);
  }
}
ImU32 alpha(ImU32 c, float a) {
  const int v = (int)((float)((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.0f, 1.0f));
  return (c & ~IM_COL32_A_MASK) | ((ImU32)v << IM_COL32_A_SHIFT);
}
ImDrawList* dl() { return ImGui::GetForegroundDrawList(); }

// ---------------------------------------------------------------- textures
struct Tex { ImTextureData* tex = nullptr; bool tried = false; ImGuiContext* context = nullptr; };
ImTextureData* make_texture(const std::vector<uint8_t>& rgba, int w, int h) {
  auto* t = IM_NEW(ImTextureData)();
  t->Create(ImTextureFormat_RGBA32, w, h);
  std::memcpy(t->GetPixels(), rgba.data(), rgba.size());
  t->UsedRect = ImTextureRect{0, 0, (unsigned short)w, (unsigned short)h};
  return t;
}

std::map<int, Tex> g_stock;
ImTextureData* stock_icon(int character) {
  if (character < 0 || character > 25) return nullptr;
  Tex& t = g_stock[character];
  if (!t.tried) {
    t.tried = true;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (host::cosmetics::standard_stock_icon(character, 0, &rgba, &w, &h) && w > 0 && h > 0) t.tex = make_texture(rgba, w, h);
  }
  if (t.tex) gx::keep_user_texture(t.tex, t.context);
  return t.tex;
}

#ifdef _WIN32
// One emoji (a whole sequence: joiners, skin tones, flags) drawn by the system's colour emoji font.
struct EmojiPainter {
  bool tried = false, ok = false;
  ID2D1Factory1* d2d = nullptr;
  IWICImagingFactory* wic = nullptr;
  IDWriteFactory* dw = nullptr;
  IDWriteTextFormat* format = nullptr;
  bool start() {
    if (tried) return ok;
    tried = true;
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    (void)co;   // already set up on this thread either way
    D2D1_FACTORY_OPTIONS options{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options, (void**)&d2d))) return false;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw))) return false;
    if (FAILED(dw->CreateTextFormat(L"Segoe UI Emoji", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 44.0f, L"en-us", &format))) return false;
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    ok = true;
    host::log("chat: emoji drawn by the system's colour emoji font");
    return true;
  }
  // :walter: and :bailey: (the game's own pictures, melee_unlocked.rc 301 and 302), 64 x 64 straight RGBA.
  bool emote(int id, std::vector<uint8_t>* rgba) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr;
    const void* data = g ? LockResource(g) : nullptr;
    if (!data) return false;
    IWICStream* st = nullptr; IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* cv = nullptr; IWICBitmapScaler* sc = nullptr;
    bool done = false;
    if (SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromMemory((BYTE*)data, SizeofResource(nullptr, r))) &&
        SUCCEEDED(wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnLoad, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(wic->CreateBitmapScaler(&sc)) &&
        SUCCEEDED(sc->Initialize(fr, 64, 64, WICBitmapInterpolationModeFant)) && SUCCEEDED(wic->CreateFormatConverter(&cv)) &&
        SUCCEEDED(cv->Initialize(sc, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
      rgba->resize(64 * 64 * 4);
      done = SUCCEEDED(cv->CopyPixels(nullptr, 64 * 4, (UINT)rgba->size(), rgba->data()));
    }
    for (IUnknown* u : {(IUnknown*)cv, (IUnknown*)sc, (IUnknown*)fr, (IUnknown*)dec, (IUnknown*)st}) if (u) u->Release();
    return done;
  }
  bool paint(const std::string& utf8, std::vector<uint8_t>* rgba) {
    if (!start()) return false;
    if (utf8 == ":walter:") return emote(301, rgba);
    if (utf8 == ":bailey:") return emote(302, rgba);
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    if (n <= 0) return false;
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), w.data(), n);
    constexpr int kSide = 64;
    IWICBitmap* bmp = nullptr;
    ID2D1RenderTarget* rt = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    bool done = false;
    if (SUCCEEDED(wic->CreateBitmap(kSide, kSide, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) &&
        SUCCEEDED(d2d->CreateWicBitmapRenderTarget(bmp, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &rt)) &&
        SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush))) {
      rt->BeginDraw();
      rt->Clear(D2D1::ColorF(0, 0, 0, 0));
      rt->DrawText(w.data(), (UINT32)w.size(), format, D2D1::RectF(0, 0, (float)kSide, (float)kSide), brush,
                   D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
      if (SUCCEEDED(rt->EndDraw())) {
        std::vector<uint8_t> bgra(kSide * kSide * 4);
        if (SUCCEEDED(bmp->CopyPixels(nullptr, kSide * 4, (UINT)bgra.size(), bgra.data()))) {
          rgba->resize(bgra.size());
          for (size_t i = 0; i < bgra.size(); i += 4) {
            const uint8_t a = bgra[i + 3];
            const auto un = [a](uint8_t c) { return (uint8_t)(a ? std::min(255, c * 255 / a) : 0); };   // straight alpha
            (*rgba)[i] = un(bgra[i + 2]); (*rgba)[i + 1] = un(bgra[i + 1]); (*rgba)[i + 2] = un(bgra[i]); (*rgba)[i + 3] = a;
          }
          done = true;
        }
      }
    }
    if (brush) brush->Release();
    if (rt) rt->Release();
    if (bmp) bmp->Release();
    return done;
  }
} g_painter;
#endif

std::map<std::string, Tex> g_emoji;
ImTextureData* emoji_texture(const std::string& cluster) {
  if (g_emoji.size() > 400 && !g_emoji.count(cluster)) return nullptr;   // a bound on what one session keeps
  Tex& t = g_emoji[cluster];
  if (!t.tried) {
    t.tried = true;
#ifdef _WIN32
    std::vector<uint8_t> rgba;
    if (g_painter.paint(cluster, &rgba)) t.tex = make_texture(rgba, 64, 64);
#endif
  }
  if (t.tex) gx::keep_user_texture(t.tex, t.context);
  return t.tex;
}

// ---------------------------------------------------------------- rich text
// A line in pieces: words in the game's font, emoji, fighter icons and anything the game's font lacks
// (accents, other scripts) in the PC font.
enum class Kind : uint8_t { Text, Space, Emoji, Icon, Other };
struct Piece { Kind kind; std::string s; ImU32 colour; int character = -1; float w = 0; };

bool emoji_code_point(int32_t cp) {
  return (cp >= 0x1F000 && cp <= 0x1FAFF) || (cp >= 0x2600 && cp <= 0x27BF) || (cp >= 0x2B00 && cp <= 0x2BFF) ||
         (cp >= 0x2190 && cp <= 0x21FF) || (cp >= 0x2300 && cp <= 0x23FF) || cp == 0x3030 || cp == 0x303D || cp == 0x3297 ||
         cp == 0x3299 || cp == 0x00A9 || cp == 0x00AE || cp == 0x2122 || cp == 0x203C || cp == 0x2049;
}
bool joins(int32_t cp) {   // what continues an emoji: the presentation selector, skin tones, keycap, tags
  return cp == 0xFE0F || cp == 0xFE0E || (cp >= 0x1F3FB && cp <= 0x1F3FF) || cp == 0x20E3 || (cp >= 0xE0020 && cp <= 0xE007F);
}

float px_text_w(float px, const std::string& s) { return practice_menu::text_width(px, s.c_str()); }
float px_other_w(float px, const std::string& s) { return ImGui::GetFont()->CalcTextSizeA(px * 0.82f, FLT_MAX, 0.0f, s.c_str()).x; }

void pieces_of(const std::string& text, ImU32 colour, float px, std::vector<Piece>& out) {
  size_t i = 0;
  std::string run;
  const auto flush = [&] {
    if (run.empty()) return;
    out.push_back({Kind::Text, run, colour, -1, px_text_w(px, run)});
    run.clear();
  };
  while (i < text.size()) {
    for (const char* emote : {":walter:", ":bailey:"}) {   // Melee Unlocked's own emotes: pictures, as emoji
      const size_t n = std::strlen(emote);
      if (text.compare(i, n, emote) == 0) { flush(); out.push_back({Kind::Emoji, emote, colour, -1, px * 1.1f}); i += n; goto next_piece; }
    }
    {
    size_t len = 0;
    const int icon = wire::icon_at(text, i, &len);
    if (icon >= 0) {
      flush();
      out.push_back({Kind::Icon, text.substr(i, len), colour, icon, px * 1.1f});
      i += len;
      continue;
    }
    const unsigned char c = (unsigned char)text[i];
    if (c == ' ') { flush(); out.push_back({Kind::Space, " ", colour, -1, px * 0.42f}); ++i; continue; }
    if (c < 0x80) { run += (char)c; ++i; continue; }
    flush();
    size_t at = i;
    const int32_t cp = wire::next_code_point(text, at);
    if (emoji_code_point(cp) || (cp >= 0x1F1E6 && cp <= 0x1F1FF)) {
      // One emoji: its code point and what joins it (a zero-width joiner takes the next one too).
      size_t end = at;
      if (cp >= 0x1F1E6 && cp <= 0x1F1FF) {   // a flag: two regional letters
        size_t k = end;
        const int32_t next = k < text.size() ? wire::next_code_point(text, k) : -1;
        if (next >= 0x1F1E6 && next <= 0x1F1FF) end = k;
      }
      for (;;) {
        size_t k = end;
        if (k >= text.size()) break;
        const int32_t next = wire::next_code_point(text, k);
        if (joins(next)) { end = k; continue; }
        if (next == 0x200D && k < text.size()) { wire::next_code_point(text, k); end = k; continue; }
        break;
      }
      out.push_back({Kind::Emoji, text.substr(i, end - i), colour, -1, px * 1.1f});
      i = end;
      continue;
    }
    // Any other character: the PC font, a run of them at a time.
    size_t end = at;
    while (end < text.size() && (unsigned char)text[end] >= 0x80) {
      size_t k = end;
      const int32_t next = wire::next_code_point(text, k);
      if (emoji_code_point(next) || (next >= 0x1F1E6 && next <= 0x1F1FF)) break;
      end = k;
    }
    const std::string other = text.substr(i, end - i);
    out.push_back({Kind::Other, other, colour, -1, px_other_w(px, other)});
    i = end;
    }
  next_piece:;
  }
  flush();
}

// The pieces broken into rows no wider than `width`: at spaces, a word too long for a row by letters.
std::vector<std::vector<Piece>> wrap(std::vector<Piece> pieces, float px, float width) {
  std::vector<std::vector<Piece>> rows(1);
  float x = 0;
  for (size_t k = 0; k < pieces.size(); ++k) {
    Piece p = pieces[k];
    if (p.kind == Kind::Space) {
      if (x > 0) { rows.back().push_back(p); x += p.w; }
      continue;
    }
    // A word: the pieces up to the next space, kept together when they fit a row.
    float word = 0;
    size_t e = k;
    while (e < pieces.size() && pieces[e].kind != Kind::Space) word += pieces[e++].w;
    if (x > 0 && x + word > width && word <= width) {
      while (!rows.back().empty() && rows.back().back().kind == Kind::Space) rows.back().pop_back();
      rows.emplace_back();
      x = 0;
    }
    for (size_t j = k; j < e; ++j) {
      Piece q = pieces[j];
      if (q.kind == Kind::Text && x + q.w > width && q.s.size() > 1) {
        // Too long even alone: letters onto the next rows.
        std::string part;
        for (char c : q.s) {
          const std::string next = part + c;
          if (x + px_text_w(px, next) > width && !part.empty()) {
            rows.back().push_back({Kind::Text, part, q.colour, -1, px_text_w(px, part)});
            rows.emplace_back();
            x = 0;
            part.assign(1, c);
          } else part = next;
        }
        q.s = part;
        q.w = px_text_w(px, part);
      } else if (x > 0 && x + q.w > width) {
        rows.emplace_back();
        x = 0;
      }
      rows.back().push_back(q);
      x += q.w;
    }
    k = e - 1;
  }
  return rows;
}
float row_width(const std::vector<Piece>& row) {
  float w = 0;
  for (const auto& p : row) w += p.w;
  return w;
}

void draw_row(const std::vector<Piece>& row, float x, float y, float px, float a) {
  for (const auto& p : row) {
    switch (p.kind) {
      case Kind::Text: practice_menu::text(dl(), x, y, px, alpha(p.colour, a), p.s.c_str(), 0.0f, true); break;
      case Kind::Space: break;
      case Kind::Icon:
        if (ImTextureData* t = stock_icon(p.character)) {
          const float s = px * 1.0f;
          dl()->AddImage(t->GetTexRef(), ImVec2(x + px * 0.05f, y + px * 0.02f), ImVec2(x + px * 0.05f + s, y + px * 0.02f + s),
                         ImVec2(0, 0), ImVec2(1, 1), alpha(kWhite, a));
        } else {
          practice_menu::text(dl(), x, y, px, alpha(p.colour, a), p.s.c_str(), 0.0f, true);
        }
        break;
      case Kind::Emoji:
        if (ImTextureData* t = emoji_texture(p.s)) {
          const float s = px * 1.05f;
          dl()->AddImage(t->GetTexRef(), ImVec2(x, y - px * 0.02f), ImVec2(x + s, y - px * 0.02f + s), ImVec2(0, 0), ImVec2(1, 1), alpha(kWhite, a));
        }
        break;
      case Kind::Other: {
        const float fs = px * 0.82f;
        dl()->AddText(nullptr, fs, ImVec2(x + px * 0.06f, y + px * 0.16f), IM_COL32(0, 0, 0, (int)(200 * a)), p.s.c_str());
        dl()->AddText(nullptr, fs, ImVec2(x, y + px * 0.1f), alpha(p.colour, a), p.s.c_str());
        break;
      }
    }
    x += p.w;
  }
}

// One feed line's pieces: time, "(Team)", the name in its port colour, the text. On the plate (`tags`, N1): "[All]
// name: text", the channel's coloured tag first, the name in its port colour (a DM's in its purple), the text white.
std::vector<Piece> line_pieces(const chat::Line& l, float px, bool with_name = true, bool tags = false) {
  std::vector<Piece> out;
  if (tags && !l.system) {   // N1 draws no time and no stock icon: the tag, the name, the words
    const std::string tag = "[" + (l.dm ? l.dm_with : l.pub ? std::string("Public") : l.party ? std::string("Party") : l.team ? std::string("Team") : std::string("All")) + "]";
    const ImU32 tc = l.dm ? kTagDm : l.pub ? kTagPublic : l.party ? kTagParty : l.team ? kTagTeam : kTagAll;
    pieces_of(tag, tc, px, out);
    out.push_back({Kind::Space, " ", kGrey, -1, px * 0.4f});
    pieces_of(l.name + ":", l.dm && l.colour < 0 ? kTagDm : port_colour(l.colour), px, out);
    out.push_back({Kind::Space, " ", kGrey, -1, px * 0.45f});
    pieces_of(l.text, kWhite, px, out);
    if (!l.original.empty()) {   // owner 12-06: a translated line says so (its own words show under the mouse)
      out.push_back({Kind::Space, " ", kGrey, -1, px * 0.3f});
      pieces_of("(tr)", kGrey, px, out);
    }
    return out;
  }
  if (!l.time.empty()) { pieces_of(l.time, kGrey, px, out); out.push_back({Kind::Space, " ", kGrey, -1, px * 0.6f}); }
  if (l.system) { pieces_of(l.text, kNote, px, out); return out; }
  const ImU32 body = l.team ? team_tint(l.team_colour) : kWhite;
  if (l.team) { pieces_of("(Team)", team_tint(l.team_colour), px, out); out.push_back({Kind::Space, " ", kGrey, -1, px * 0.42f}); }
  if (with_name) {
    if (l.fighter >= 0) { out.push_back({Kind::Icon, "", port_colour(l.colour), l.fighter, px * 1.1f}); out.push_back({Kind::Space, " ", kGrey, -1, px * 0.25f}); }
    pieces_of(l.name + ":", port_colour(l.colour), px, out);
    out.push_back({Kind::Space, " ", kGrey, -1, px * 0.5f});
  }
  pieces_of(l.text, body, px, out);
  return out;
}

// ---------------------------------------------------------------- plates
// The input line's plate: a soft dark field with one thin, quiet line around it (the owner's pick).
void name_plate(float x0, float y0, float x1, float y1, float u) {
  const float r = 3 * u;
  dl()->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(18, 14, 14, 199), IM_COL32(18, 14, 14, 199),
                                IM_COL32(4, 3, 3, 224), IM_COL32(4, 3, 3, 224));
  dl()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(200, 204, 214, 72), r, 0, std::max(1.0f, u));
}
// The one chat plate (owner's picks N1 / NK4 / PB3): Melee's help plate, measured on N1 at 1080 lines: a 4 px white
// rim (235,238,240 at 88%), a 2 px gap, a 1 px faint inner line, the field 18,18,29 at 88%, corners 10 round.
// Owner 12-07 (N1_pair): the rim on whole pixels, 4 solid at 1080 lines (an anti-aliased stroke spreads a 4 px rim over
// 5 soft ones, which read thinner and greyer than the mockup's), its white at 91%; the inner line on a whole pixel too.
void melee_plate(float x0, float y0, float x1, float y1, float u, float a = 1.0f) {
  x0 = std::floor(x0); y0 = std::floor(y0); x1 = std::floor(x1); y1 = std::floor(y1);
  const float rim = std::max(2.0f, std::round(4 * u)), r = std::round(10 * u), gap = std::max(1.0f, std::round(2 * u));
  dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), alpha(IM_COL32(18, 18, 29, 225), a), r);
  // ImGui's stroke is solid over (thickness - 1) with a 1 px fade each side: rim + 0.5 drew 4 solid pixels and no soft
  // edge at 1080 lines (rim alone 3 and a soft one, rim + 1 five; measured on chatlook5 captures).
  dl()->AddRect(ImVec2(x0 + rim * 0.5f, y0 + rim * 0.5f), ImVec2(x1 - rim * 0.5f, y1 - rim * 0.5f), alpha(IM_COL32(240, 240, 244, 232), a),
                r - rim * 0.5f, 0, rim + 0.5f);
  const float in = rim + gap + 0.5f;   // the middle of the pixel after the gap
  dl()->AddRect(ImVec2(x0 + in, y0 + in), ImVec2(x1 - in, y1 - in), alpha(IM_COL32(240, 240, 255, 125), a), std::max(1.0f, r - in), 0, 1.0f);
}
// The select's navy frame: a silver rim around a deep navy field.
void navy_plate(float x0, float y0, float x1, float y1, float u, float a = 1.0f) {
  const float r = 6 * u;
  dl()->AddRectFilled(ImVec2(x0 - 4 * u, y0 - 4 * u), ImVec2(x1 + 4 * u, y1 + 4 * u), alpha(IM_COL32(127, 134, 150, 255), a), r + 4 * u);
  dl()->AddRectFilled(ImVec2(x0 - 2 * u, y0 - 2 * u), ImVec2(x1 + 2 * u, y1 + 2 * u), alpha(IM_COL32(29, 32, 41, 255), a), r + 2 * u);
  dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), alpha(IM_COL32(201, 206, 216, 255), a), r);
  const float b = 2 * u;
  dl()->AddRectFilledMultiColor(ImVec2(x0 + b, y0 + b), ImVec2(x1 - b, y1 - b), alpha(IM_COL32(14, 20, 48, 236), a),
                                alpha(IM_COL32(14, 20, 48, 236), a), alpha(IM_COL32(4, 6, 18, 242), a), alpha(IM_COL32(4, 6, 18, 242), a));
}

// ---------------------------------------------------------------- the input line
bool g_input_plain = false;   // the beta's one plate (N1) is round the input already: no plate of its own
void input_line(float x0, float y0, float x1, float y1, float u, float px, const chat::Typer* t, double time, bool show_name) {
  if (!g_input_plain) name_plate(x0, y0, x1, y1, u);
  const float pad = 16 * u, cy = (y0 + y1) * 0.5f, ty = cy - px * 0.5f;
  if (!t) {
    const char* idle = "Y: Chat    U: Team";
    practice_menu::text(dl(), x0 + pad, ty, px, kHint, idle, 0.0f, true);   // left aligned, as the typed text
    return;
  }
  float x = x0 + pad;
  if (g_input_plain) {   // N1 / N2: "[All] name: text", the channel first, as the lines read
    // N2: the channel the line goes to, in the colour the lines' tags use (Tab / D-pad Up steps it)
    const int ch = t->channel;
    const std::string tag = ch == chat::kChTeam ? std::string("[Team]") : ch == chat::kChParty ? std::string("[Party]")
                          : ch == chat::kChDm ? "[" + t->channel_name + "]" : ch == chat::kChPublic ? std::string("[Public]")
                          : std::string("[All]");
    const ImU32 tc = ch == chat::kChTeam ? kTagTeam : ch == chat::kChParty ? kTagParty : ch == chat::kChDm ? kTagDm
                   : ch == chat::kChPublic ? kTagPublic : kTagAll;
    practice_menu::text(dl(), x, ty, px, tc, tag.c_str(), 0.0f, true);
    x += practice_menu::text_width(px, tag.c_str()) + px * 0.35f;
    if (!t->name.empty()) {
      const std::string n = t->name + ":";
      practice_menu::text(dl(), x, ty, px, port_colour(t->colour), n.c_str(), 0.0f, true);
      x += practice_menu::text_width(px, n.c_str()) + px * 0.35f;
    }
  } else {
  if (show_name && !t->name.empty()) {
    practice_menu::text(dl(), x, ty, px, port_colour(t->colour), t->name.c_str(), 0.0f, true);
    x += practice_menu::text_width(px, t->name.c_str()) + px * 0.45f;
  }
  const char* who = t->team ? "Team:" : "All:";
  practice_menu::text(dl(), x, ty, px, t->team ? kGold : IM_COL32(214, 218, 226, 255), who, 0.0f, true);
  x += practice_menu::text_width(px, who) + px * 0.45f;
  }
  // The emoji button at the end (the picker opens on it); N1's plate has none (Ctrl+E and the controller's D open it).
  const float eb = px * 1.1f, ex = x1 - pad - eb;
  if (ImTextureData* e = g_input_plain ? nullptr : emoji_texture("\xF0\x9F\x99\x82")) dl()->AddImage(e->GetTexRef(), ImVec2(ex, cy - eb * 0.5f), ImVec2(ex + eb, cy + eb * 0.5f),
                                                                           ImVec2(0, 0), ImVec2(1, 1), alpha(kWhite, t->picker ? 1.0f : 0.8f));
  // The text, its tail when it is longer than the field, then the caret.
  const float room = ex - px * 0.4f - x;
  std::vector<Piece> ps;
  pieces_of(t->text, kWhite, px, ps);
  float total = 0;
  for (const auto& p : ps) total += p.w;
  size_t first = 0;
  while (first < ps.size() && total > room - px * 0.3f) total -= ps[first++].w;
  std::vector<Piece> tail(ps.begin() + (long)first, ps.end());
  dl()->PushClipRect(ImVec2(x, y0), ImVec2(ex, y1), true);
  draw_row(tail, x, ty, px, 1.0f);
  if (g_input_plain) {   // N1: an underline caret after the text (18 x 3 at 1080 lines), always on
    const float cx = x + total + px * 0.2f;
    dl()->AddRectFilled(ImVec2(cx, cy + px * 0.5f), ImVec2(cx + 18 * u, cy + px * 0.5f + 3 * u), kWhite);
  } else if (std::fmod(time, 1.0) < 0.6) {
    const float cx = x + total + px * 0.08f;
    dl()->AddRectFilled(ImVec2(cx, cy - px * 0.52f), ImVec2(cx + std::max(2.0f, 3 * u), cy + px * 0.52f), kWhite);
  }
  dl()->PopClipRect();
}

// ---------------------------------------------------------------- the feed
struct Shown { const chat::Line* line; float a; };
std::vector<Shown> shown_lines(const chat::View& v, bool open, size_t most) {
  std::vector<Shown> out;
  for (const auto& l : v.lines) {
    float a = 1.0f;
    if (!open) {
      // owner 12-04: a direct message stays 20 to 30 s; the beta (N3): the others fainter, gone after 6 s
      const bool beta = picks();   // N3: the others fainter, gone after 6 s
      const float life = l.dm ? 30.0f : beta ? 6.0f : 10.0f;
      if (l.age >= life) continue;
      if (l.age > life - 2.0f) a = (life - l.age) / 2.0f;
      if (beta && !l.dm) a *= 0.72f;
    }
    out.push_back({&l, a});
  }
  if (out.size() > most) out.erase(out.begin(), out.end() - (long)most);
  return out;
}

// Lines stacked up from `bottom`, inside x0..x1 (`right`: each row ends at x1). Returns the top used.
float feed_up(const std::vector<Shown>& lines, float x0, float x1, float bottom, float top_limit, float px, bool right, bool two_row = false,
              float* used_x0 = nullptr, float* used_x1 = nullptr, bool tags = false) {
  const float lh = px * 1.32f, gap = two_row ? px * 0.5f : px * 0.12f;
  float y = bottom;
  for (size_t k = lines.size(); k-- > 0;) {
    const chat::Line& l = *lines[k].line;
    std::vector<std::vector<Piece>> rows;
    if (two_row && !l.system) {
      std::vector<Piece> head, body;
      if (!l.time.empty()) pieces_of(l.time + " ", kGrey, px * 0.92f, head);
      if (l.team) { pieces_of("(Team)", team_tint(l.team_colour), px * 0.92f, head); head.push_back({Kind::Space, " ", kGrey, -1, px * 0.4f}); }
      if (l.fighter >= 0) { head.push_back({Kind::Icon, "", port_colour(l.colour), l.fighter, px * 1.0f}); head.push_back({Kind::Space, " ", kGrey, -1, px * 0.25f}); }
      pieces_of(l.name, port_colour(l.colour), px * 0.92f, head);
      pieces_of(l.text, l.team ? team_tint(l.team_colour) : kWhite, px, body);
      auto br = wrap(body, px, x1 - x0);
      rows.push_back(head);
      for (auto& r : br) rows.push_back(std::move(r));
    } else {
      rows = wrap(line_pieces(l, px, true, tags), px, x1 - x0);
    }
    const float h = (float)rows.size() * lh;
    if (y - h < top_limit) break;
    y -= h;
    if (!l.original.empty()) {   // a translated line under the mouse: the sender's own words above it
      const ImVec2 m = ImGui::GetIO().MousePos;
      if (m.x >= x0 && m.x <= x1 && m.y >= y && m.y <= y + h) {
        const float tw = practice_menu::text_width(px * 0.9f, l.original.c_str()) + px;
        dl()->AddRectFilled(ImVec2(x0, y - px * 1.4f), ImVec2(x0 + tw, y - px * 0.1f), IM_COL32(18, 18, 29, 235), 4.0f);
        practice_menu::text(dl(), x0 + px * 0.5f, y - px * 1.25f, px * 0.9f, kHint, l.original.c_str(), 0.0f, true);
      }
    }
    float ry = y;
    for (const auto& r : rows) {
      const float w = row_width(r);
      if (used_x0) *used_x0 = std::min(*used_x0, right ? x1 - w : x0);
      if (used_x1) *used_x1 = std::max(*used_x1, right ? x1 : x0 + w);
      draw_row(r, right ? x1 - w : x0, ry, (two_row && &r == &rows.front() && !l.system) ? px * 0.92f : px, lines[k].a);
      ry += lh;
    }
    y -= gap;
  }
  return y;
}

// ---------------------------------------------------------------- the picker and the controller keyboards
void picker(float x0, float x1, float bottom, float u, float px, bool fighters, int sel) {
  const int count = fighters ? (int)wire::icon_codes().size() : (int)chat::pad::emoji().size();
  const float w = x1 - x0, pad = 10 * u;
  const int cols = std::max(4, (int)std::floor((w - 2 * pad) / (px * 1.9f)));
  const float cell = (w - 2 * pad) / cols;
  const int rows = (count + cols - 1) / cols;
  const float head = px * 1.5f, h = pad * 2 + head + rows * cell;
  const float y0 = bottom - h;
  navy_plate(x0, y0, x1, bottom, u);
  float tx = x0 + pad;
  for (int k = 0; k < 2; ++k) {
    const char* name = k ? "Fighters" : "Emoji";
    const float tw = practice_menu::text_width(px * 0.85f, name) + px * 0.9f;
    const bool on = (k == 1) == fighters;
    if (on) dl()->AddRectFilled(ImVec2(tx, y0 + pad), ImVec2(tx + tw, y0 + pad + px * 1.15f), kGold, 3 * u);
    practice_menu::text(dl(), tx + px * 0.45f, y0 + pad + px * 0.1f, px * 0.85f, on ? IM_COL32(27, 19, 0, 255) : IM_COL32(201, 207, 220, 255), name, 0.0f, !on);
    tx += tw + 6 * u;
  }
  const float gy = y0 + pad + head;
  for (int i = 0; i < count; ++i) {
    const float cx = x0 + pad + (i % cols) * cell, cy = gy + (i / cols) * cell;
    if (i == sel) {
      dl()->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), IM_COL32(248, 216, 28, 80), 4 * u);
      dl()->AddRect(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), kGold, 4 * u, 0, 2 * u);
    }
    ImTextureData* t = fighters ? stock_icon(wire::icon_codes()[(size_t)i].character) : emoji_texture(chat::pad::emoji()[(size_t)i]);
    const float in = cell * 0.14f;
    if (t) dl()->AddImage(t->GetTexRef(), ImVec2(cx + in, cy + in), ImVec2(cx + cell - in, cy + cell - in));
  }
}

void mute_list(const chat::View& v, float x0, float x1, float bottom, float u, float px, int sel) {
  const float pad = 10 * u, lh = px * 1.4f;
  const int rows = std::max(1, (int)v.mute_names.size());
  const float h = pad * 2 + lh * (rows + 1);
  const float y0 = bottom - h;
  navy_plate(x0, y0, x1, bottom, u);
  practice_menu::text(dl(), x0 + pad, y0 + pad, px * 0.9f, kGrey, "Mute", 0.0f, true);
  if (v.mute_names.empty()) {
    practice_menu::text(dl(), x0 + pad, y0 + pad + lh, px, kNote, "Nobody has written yet", 0.0f, true);
    return;
  }
  for (int i = 0; i < (int)v.mute_names.size(); ++i) {
    const float y = y0 + pad + lh * (i + 1);
    if (i == sel) dl()->AddRectFilled(ImVec2(x0 + pad * 0.5f, y - px * 0.1f), ImVec2(x1 - pad * 0.5f, y + px * 1.2f), IM_COL32(248, 216, 28, 70), 3 * u);
    practice_menu::text(dl(), x0 + pad, y, px, kWhite, v.mute_names[(size_t)i].c_str(), 0.0f, true);
    if (v.mute_on[(size_t)i]) {
      const char* m = "Muted";
      practice_menu::text(dl(), x1 - pad - practice_menu::text_width(px, m), y, px, kGold, m, 0.0f, true);
    }
  }
}

// The word bar's chips: the C-stick's four directions, the partial word's completions.
float chips(const std::vector<std::string>& words, float x, float y, float x1, float u, float px) {
  static const char* const kDir[4] = {"<", "^", ">", "v"};
  float cx = x;
  for (size_t k = 0; k < words.size() && k < 4; ++k) {
    const float w = practice_menu::text_width(px, words[k].c_str()) + px * 1.6f;
    if (cx + w > x1) break;
    if (picks()) {   // NK4: gold-edged chips, the first orange (its D-pad direction still picks it)
      const bool first = k == 0;
      dl()->AddRectFilled(ImVec2(cx, y), ImVec2(cx + w, y + px * 1.3f), first ? IM_COL32(255, 144, 0, 255) : IM_COL32(12, 12, 16, 255), 4 * u);
      dl()->AddRect(ImVec2(cx, y), ImVec2(cx + w, y + px * 1.3f), IM_COL32(230, 180, 40, 255), 4 * u, 0, 1.5f * u);
      const float tw = practice_menu::text_width(px, words[k].c_str());
      practice_menu::text(dl(), cx + (w - tw) * 0.5f, y + px * 0.12f, px, first ? IM_COL32(24, 14, 4, 255) : IM_COL32(255, 214, 80, 255),
                          words[k].c_str(), 0.0f, true);
      cx += w + 6 * u;
      continue;
    }
    dl()->AddRectFilled(ImVec2(cx, y), ImVec2(cx + w, y + px * 1.3f), IM_COL32(255, 255, 255, 26), px * 0.65f);
    dl()->AddRect(ImVec2(cx, y), ImVec2(cx + w, y + px * 1.3f), IM_COL32(200, 206, 220, 110), px * 0.65f, 0, std::max(1.0f, u));
    practice_menu::text(dl(), cx + px * 0.35f, y + px * 0.15f, px * 0.8f, kGold, kDir[k], 0.0f, false);
    practice_menu::text(dl(), cx + px * 1.05f, y + px * 0.12f, px, kWhite, words[k].c_str(), 0.0f, true);
    cx += w + 6 * u;
  }
  return y + px * 1.3f;
}

void keys_grid(const chat::pad::Keyboard& k, float x0, float x1, float y, float u, float px) {
  const int cols = chat::pad::kGridCols;
  const float gap = 4 * u, cell = std::min(px * 2.0f, (x1 - x0 - gap * (cols - 1)) / cols);
  for (int r = 0; r < chat::pad::kGridRows; ++r) {
    const char* row = chat::pad::grid_row(k.symbols(), r);
    for (int c = 0; c < cols && row[c]; ++c) {
      const float cx = x0 + c * (cell + gap), cy = y + r * (cell + gap);
      const bool on = r == k.grid_row_at() && c == k.grid_col_at();
      if (picks()) {   // NK4: dark keys with gold edges and gold letters; the key under the cursor orange
        dl()->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), on ? IM_COL32(255, 144, 0, 255) : IM_COL32(12, 12, 16, 255), 4 * u);
        dl()->AddRect(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), IM_COL32(230, 180, 40, 255), 4 * u, 0, 1.5f * u);
        char s[2] = {row[c], 0};
        if (k.caps() && s[0] >= 'a' && s[0] <= 'z') s[0] = (char)(s[0] - 'a' + 'A');
        const float tw = practice_menu::text_width(cell * 0.6f, s);
        practice_menu::text(dl(), cx + (cell - tw) * 0.5f, cy + cell * 0.18f, cell * 0.6f, on ? IM_COL32(24, 14, 4, 255) : IM_COL32(255, 214, 80, 255),
                            s, 0.0f, true);
        continue;
      }
      if (on) {
        dl()->AddRectFilled(ImVec2(cx - 2 * u, cy - 2 * u), ImVec2(cx + cell + 2 * u, cy + cell + 2 * u), kWhite, 5 * u);
        dl()->AddRectFilledMultiColor(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), IM_COL32(255, 230, 74, 255), IM_COL32(255, 230, 74, 255),
                                      IM_COL32(240, 196, 20, 255), IM_COL32(240, 196, 20, 255));
      } else {
        dl()->AddRectFilledMultiColor(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), IM_COL32(38, 51, 110, 255), IM_COL32(38, 51, 110, 255),
                                      IM_COL32(20, 28, 74, 255), IM_COL32(20, 28, 74, 255));
        dl()->AddRect(ImVec2(cx, cy), ImVec2(cx + cell, cy + cell), IM_COL32(141, 150, 176, 255), 4 * u, 0, std::max(1.0f, u));
      }
      char s[2] = {row[c], 0};
      if (k.caps() && s[0] >= 'a' && s[0] <= 'z') s[0] = (char)(s[0] - 'a' + 'A');
      const float tw = practice_menu::text_width(cell * 0.6f, s);
      practice_menu::text(dl(), cx + (cell - tw) * 0.5f, cy + cell * 0.18f, cell * 0.6f, on ? IM_COL32(27, 19, 0, 255) : IM_COL32(238, 241, 247, 255), s, 0.0f, !on);
    }
  }
}

void keys_wheel(const chat::pad::Keyboard& k, float cx, float cy, float r, float u) {
  const float ps = r * 0.8f;
  const char* const* petals = chat::pad::petals(k.symbols());
  for (int i = 0; i < 8; ++i) {
    const float a = -1.5707963f + i * 0.7853982f;
    const float px = cx + r * std::cos(a), py = cy + r * std::sin(a);
    const bool on = i == k.petal();
    if (on) dl()->AddCircleFilled(ImVec2(px, py), ps * 0.5f + 3 * u, kGold, 32);
    dl()->AddCircleFilled(ImVec2(px, py), ps * 0.5f, on ? IM_COL32(38, 51, 110, 255) : IM_COL32(20, 28, 70, 225), 32);
    if (!on) dl()->AddCircle(ImVec2(px, py), ps * 0.5f, IM_COL32(154, 163, 187, 255), 32, std::max(1.0f, u));
    // Top, right, bottom, left: Y, X, A, B.
    static const float kOff[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    static const ImU32 kBadge[4] = {IM_COL32(201, 204, 212, 255), IM_COL32(201, 204, 212, 255), IM_COL32(20, 163, 58, 255), IM_COL32(200, 36, 26, 255)};
    const float d = ps * 0.27f, fs = ps * 0.3f;
    for (int j = 0; j < 4; ++j) {
      const float lx = px + kOff[j][0] * d, ly = py + kOff[j][1] * d;
      if (on) dl()->AddCircleFilled(ImVec2(lx, ly), fs * 0.62f, kBadge[j], 20);
      char s[2] = {petals[i][j], 0};
      if (k.caps() && s[0] >= 'a' && s[0] <= 'z') s[0] = (char)(s[0] - 'a' + 'A');
      const float tw = practice_menu::text_width(fs, s);
      practice_menu::text(dl(), lx - tw * 0.5f, ly - fs * 0.5f, fs, on && j < 2 ? IM_COL32(17, 17, 17, 255) : kWhite, s, 0.0f, !on);
    }
  }
  dl()->AddCircleFilled(ImVec2(cx, cy), r * 0.32f, IM_COL32(26, 31, 46, 255), 32);
  dl()->AddCircleFilled(ImVec2(cx, cy), r * 0.32f - 2 * u, IM_COL32(176, 182, 196, 255), 32);
}

// A controller keyboard above the input line, `x0`..`x1` wide; returns its top.
float pad_keyboard(const chat::View& v, const chat::Typer& t, float x0, float x1, float bottom, float u, float px) {
  const chat::pad::Keyboard& k = t.keys;
  if (k.page() == chat::pad::Page::Picker) { picker(x0, x1, bottom, u, px, k.picker_fighters(), k.picker_index()); return bottom - px * 8; }
  if (k.page() == chat::pad::Page::Mute) { mute_list(v, x0, x1, bottom, u, px, k.mute_row()); return bottom - px * 8; }
  const float pad = 10 * u, w = x1 - x0;
  const float cpx = px * 0.85f;
  const bool grid = k.layout() == chat::pad::Layout::Grid;
  float body_h;
  if (grid) {
    const float gap = 4 * u, cell = std::min(px * 2.0f, (w - 2 * pad - gap * 9) / 10);
    body_h = 3 * cell + 2 * gap;
  } else {
    body_h = std::min(w * 0.42f, px * 9.5f);
  }
  const float legend_h = px * 1.25f, chips_h = cpx * 1.3f;
  const float h = pad * 2 + chips_h + 6 * u + body_h + 6 * u + legend_h;
  const float y0 = bottom - h;
  if (picks()) melee_plate(x0, y0, x1, bottom, u, 0.97f); else navy_plate(x0, y0, x1, bottom, u, 0.97f);
  float y = chips(chat::pad::word_bar(t.text), x0 + pad, y0 + pad, x1 - pad, u, cpx) + 6 * u;
  if (grid) keys_grid(k, x0 + pad, x1 - pad, y, u, px);
  else {
    const float r = body_h * 0.36f;
    keys_wheel(k, x0 + pad + body_h * 0.5f, y + body_h * 0.5f, r, u);
    // Beside the wheel: what its buttons do.
    const float lx = x0 + pad + body_h + 10 * u;
    practice_menu::legend(dl(), lx, y + body_h * 0.25f, u * 0.75f, "A:Space|B:Delete", 1.0f, true);
    practice_menu::legend(dl(), lx, y + body_h * 0.5f, u * 0.75f, "X:Capital|Y:Grid", 1.0f, true);
    practice_menu::legend(dl(), lx, y + body_h * 0.75f, u * 0.75f, "Z:123|D:Emoji", 1.0f, true);
  }
  y += body_h + 6 * u;
  practice_menu::legend(dl(), x0 + pad, y + legend_h * 0.5f, u * 0.7f, grid ? (k.nk4() ? "A:Type|X:Delete|Y:Space|S:Send|Z:123|D:Emoji" : "R:Space|L:Del|Z:123|S:Send|Y:Wheel|D:Emoji") : "R:Space|L:Del|S:Send|D:Team", 1.0f, true);
  return y0;
}

// ---------------------------------------------------------------- one block: lines, keyboards, input
struct Block {
  float x0, x1, top, bottom;   // the whole block; the input line is the last row
  float plate_h;
  bool right = false;          // rows end on x1 (the corner block)
  bool two_row = false;        // name over text (the narrow side bar)
  bool always_plate = false;   // the input plate shows when nobody types (the select)
  size_t most = 6;
  bool panel = false;          // a soft dark panel under the lines (a match, chat_feed_bg 1)
  float rest_drop = 0;          // nobody typing: the lines this much lower (the select: their bottom on the card's)
  float input_dx = 0;           // the input line this much right of the lines (the select: clear of YouGame's party box)
  bool quiet_plate = false;     // N3: nobody typing, the lines still on the plate (fainter, no rule), gone with them
};

// Where the lines were drawn last frame (the panel's box): the mouse grabs the chat there.
struct { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool ok = false; } g_drawn;

void draw_block(const chat::View& v, const Block& b, float u, float px, double time) {
  g_drawn.ok = false;
  const chat::Typer* t = v.typers.empty() ? nullptr : &v.typers.front();
  const bool open = t != nullptr;
  float bottom = b.bottom + (open || b.always_plate ? 0.0f : b.rest_drop);
  // The owner's pick N1 (and N2, N3, NK4), measured on its 1920 x 1150 picture (the game 1314 x 1080 from x 303): one
  // white-edged plate 14 wider than the lines each side; typing, your line in the plate's foot (42 tall) under a 2 px
  // rule, the lines above it, the plate's top 10 over them; nobody typing (N3), the lines alone, fainter, 8 in from
  // the foot, and no plate once they are gone. Drawn under them (channel 0) once their top is known.
  if (picks() && !(t && (t->picker || t->mute_list)) && (open || b.quiet_plate)) {
    const float in = 14 * u, px0 = b.x0 + b.input_dx - in, px1 = b.x1 + b.input_dx + in, pb = b.bottom;
    const auto lines = shown_lines(v, open, open && t->pad ? std::min<size_t>(b.most, 3) : b.most);
    if (!open && lines.empty()) return;
    float a = open ? 1.0f : 0.0f;
    for (const auto& s : lines) if (!open) a = std::max(a, s.a);
    dl()->ChannelsSplit(2); dl()->ChannelsSetCurrent(1);
    const float row = 42 * u;
    float lines_bottom = pb - 8 * u;
    if (open) {
      g_input_plain = true;
      input_line(px0 - 2 * u, pb - row, px1, pb - 4 * u, u, px, t, time, t->pad);
      g_input_plain = false;
      lines_bottom = pb - row - 4 * u;
    }
    float lx0 = px1, lx1 = px0;
    const float top = lines.empty() ? lines_bottom + 4 * u : feed_up(lines, px0 + in, px1 - in, lines_bottom, b.top, px, false, false, &lx0, &lx1, true);
    const float plate_top = top - 6 * u;
    dl()->ChannelsSetCurrent(0);
    melee_plate(px0, plate_top, px1, pb, u, open ? 1.0f : 0.78f * a);
    if (open && !lines.empty())
      dl()->AddRectFilled(ImVec2(px0 + in, pb - row), ImVec2(px1 - 18 * u, pb - row + 2 * u), IM_COL32(200, 200, 210, 255));
    dl()->ChannelsMerge();
    g_drawn = {px0, plate_top, px1, pb, true};
    if (open && t->pad) pad_keyboard(v, *t, std::max(px0, px1 - 416 * u), px1, plate_top - 10 * u, u, px);
    return;
  }
  if (open || b.always_plate) {
    input_line(b.x0 + b.input_dx, b.bottom - b.plate_h, b.x1 + b.input_dx, b.bottom, u, px, t, time, t && t->pad);
    bottom = b.bottom - b.plate_h - 8 * u;
  }
  // Other controllers typing at the same time: their own input lines above.
  for (size_t i = 1; i < v.typers.size(); ++i) {
    input_line(b.x0 + b.input_dx, bottom - b.plate_h, b.x1 + b.input_dx, bottom, u, px, &v.typers[i], time, true);
    bottom -= b.plate_h + 8 * u;
  }
  if (t && t->pad) bottom = pad_keyboard(v, *t, b.x0, b.x1, bottom, u, px) - 8 * u;
  else if (t && t->picker) { picker(b.x0, b.x1, bottom, u, px, t->picker_fighters, t->picker_index); return; }
  else if (t && t->mute_list) { mute_list(v, b.x0, b.x1, bottom, u, px, t->mute_row); return; }
  const auto shown = shown_lines(v, open || b.always_plate, b.most);
  if (!b.panel || shown.empty()) {
    float ux0 = b.x1, ux1 = b.x0;
    const float top = feed_up(shown, b.x0, b.x1, bottom, b.top, px, b.right, b.two_row, &ux0, &ux1);
    if (ux1 > ux0) g_drawn = {ux0, top, ux1, bottom, true};
    return;
  }
  // The panel goes under the lines: drawn after them on a lower channel, as big as the rows they took, fading with them.
  float a = 0.0f, ux0 = b.x1, ux1 = b.x0;
  for (const auto& s : shown) a = std::max(a, s.a);
  dl()->ChannelsSplit(2);
  dl()->ChannelsSetCurrent(1);
  const float top = feed_up(shown, b.x0, b.x1, bottom, b.top, px, b.right, b.two_row, &ux0, &ux1);
  dl()->ChannelsSetCurrent(0);
  if (ux1 > ux0) {
    const float m = px * 0.45f;
    dl()->AddRectFilled(ImVec2(ux0 - m, top + px * 0.12f - m * 0.6f), ImVec2(ux1 + m, bottom + m * 0.6f),
                        alpha(IM_COL32(6, 9, 26, 165), a), px * 0.35f);
    g_drawn = {ux0 - m, top, ux1 + m, bottom + m * 0.6f, true};
  }
  dl()->ChannelsMerge();
}

// ---------------------------------------------------------------- moving the chat in a match (owner 11-29)
// The mouse grabs the chat where its lines are and drops it anywhere on the picture; it then stays there
// (position 5, saved with the settings). A faint outline shows while it is held.
void drag(const chat::View& v, const Frame& f, const Block& b, float gw, float gh) {
  static bool held = false;
  static float off_x = 0, off_y = 0;
  const ImGuiIO& io = ImGui::GetIO();
  ImVec2 m = io.MousePos;
  bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left), down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
  {   // Tests only (MELEE_TEST_CHAT_DRAG=<x>,<y>, fractions of the picture): the mouse grabs the chat's middle once
      // it shows in a match and carries it there over 30 frames, then lets go, as a player's drag would.
    static int step = -1;
    static float gx = 0, gy = 0, tx = 0, ty = 0;
    static const char* want = host::test_env::getenv("MELEE_TEST_CHAT_DRAG");
    if (want && *want && step < 32 && (step >= 0 || g_drawn.ok)) {
      if (step < 0) {
        gx = (g_drawn.x0 + g_drawn.x1) * 0.5f; gy = (g_drawn.y0 + g_drawn.y1) * 0.5f;
        float fx = 0.5f, fy = 0.5f;
        std::sscanf(want, "%f,%f", &fx, &fy);
        tx = f.game_x0 + fx * gw; ty = f.game_y0 + fy * gh;
        host::log("chat: test drag from %.0f,%.0f to %.0f,%.0f", gx, gy, tx, ty);
      }
      ++step;
      const float k = std::clamp((step - 2) / 28.0f, 0.0f, 1.0f);   // pressed on the chat first, then carried
      m = ImVec2(gx + (tx - gx) * k, gy + (ty - gy) * k);
      clicked = step == 1; down = step <= 30;
      if (step == 31) host::log("chat: test drag let go");
    }
  }
  if (!held) {
    if (!g_drawn.ok || !clicked || io.WantCaptureMouse) return;
    if (m.x < g_drawn.x0 || m.x > g_drawn.x1 || m.y < g_drawn.y0 || m.y > g_drawn.y1) return;
    held = true;
    off_x = b.x1 - m.x; off_y = b.bottom - m.y;   // the grab point stays under the mouse
  }
  if (!down) { held = false; chat::mark_settings_changed(); return; }
  chat::Settings s = v.settings;
  const float w = b.x1 - b.x0;
  s.feed_position = 5;
  s.feed_x = std::clamp((m.x + off_x - f.game_x0) / std::max(1.0f, gw), std::min(1.0f, w / std::max(1.0f, gw)), 1.0f);
  s.feed_y = std::clamp((m.y + off_y - f.game_y0) / std::max(1.0f, gh), 0.1f, 1.0f);
  chat::set_settings(s);
  if (g_drawn.ok) dl()->AddRect(ImVec2(g_drawn.x0, g_drawn.y0), ImVec2(g_drawn.x1, g_drawn.y1), IM_COL32(214, 218, 226, 140), 6.0f, 0, 2.0f);
}

// ---------------------------------------------------------------- bubbles over the fighters
// A short line (or only emoji and fighter icons) from a player in the match pops up over their P1-P4
// tag for 3 s, in their port colour, kept on the picture when the fighter is off it.
void bubbles(const chat::View& v, const Frame& f, float u, float px) {
  if (!f.in_match || v.settings.bubbles == 0) return;
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  int done = 0;   // one bubble a port: its newest line
  for (size_t k = v.lines.size(); k-- > 0;) {
    const chat::Line& l = v.lines[k];
    if (l.age >= 3.0f) break;
    if (l.system || l.port < 0 || l.port > 3 || (done & (1 << l.port))) continue;
    const Frame::Tag& tag = f.tags[l.port];
    if (!tag.on) continue;
    std::vector<Piece> ps;
    pieces_of(l.text, kWhite, px, ps);
    bool icons_only = true;
    for (const auto& p : ps) if (p.kind != Kind::Emoji && p.kind != Kind::Icon && p.kind != Kind::Space) icons_only = false;
    const bool pb3 = picks();
    if (!icons_only && (v.settings.bubbles < 2 || wire::char_count(l.text) > (pb3 ? 60 : 24))) continue;
    if (pb3) {   // the owner's pick PB3: Melee's white-edged plate, a white point, up to two rows
      done |= 1 << l.port;
      const float bpx = icons_only ? px * 1.35f : px, a = l.age > 2.5f ? (3.0f - l.age) / 0.5f : 1.0f;
      std::string one = l.text, two;
      std::vector<Piece> p1, p2;
      pieces_of(one, kWhite, bpx, p1);
      const float most = 330 * u;
      if (row_width(p1) > most) {   // split at the space nearest the middle
        size_t cut = std::string::npos;
        for (size_t i = 0; i < one.size(); ++i)
          if (one[i] == ' ' && (cut == std::string::npos || (i > one.size() / 2 ? i - one.size() / 2 : one.size() / 2 - i) <
                                (cut > one.size() / 2 ? cut - one.size() / 2 : one.size() / 2 - cut))) cut = i;
        if (cut != std::string::npos) { two = one.substr(cut + 1); one = one.substr(0, cut); p1.clear(); pieces_of(one, kWhite, bpx, p1); pieces_of(two, kWhite, bpx, p2); }
      }
      const float w = std::max(row_width(p1), row_width(p2)), pad = 12 * u, row_h = bpx * 1.3f;
      const float h = row_h * (p2.empty() ? 1 : 2) + 10 * u;
      // 12-06 (a real match): 26 above the tag's point sat over the P2 letters; the point now sits 6 above them
      float cx = f.game_x0 + tag.x / 640.0f * gw, bottom = f.game_y0 + tag.y / 480.0f * gh - 100 * u;
      cx = std::clamp(cx, f.game_x0 + w * 0.5f + pad + 8 * u, f.game_x1 - w * 0.5f - pad - 8 * u);
      bottom = std::clamp(bottom, f.game_y0 + h + 12 * u, f.game_y0 + 760 * u);
      const float x0 = cx - w * 0.5f - pad, x1 = cx + w * 0.5f + pad, y0 = bottom - h;
      melee_plate(x0, y0, x1, bottom, u, a);
      dl()->AddTriangleFilled(ImVec2(cx - 8 * u, bottom), ImVec2(cx + 8 * u, bottom), ImVec2(cx, bottom + 10 * u), alpha(IM_COL32(236, 238, 244, 255), a));
      draw_row(p1, cx - row_width(p1) * 0.5f, y0 + 5 * u, bpx, a);
      if (!p2.empty()) draw_row(p2, cx - row_width(p2) * 0.5f, y0 + 5 * u + row_h, bpx, a);
      continue;
    }
    done |= 1 << l.port;
    const float bpx = icons_only ? px * 1.35f : px;
    if (icons_only) { ps.clear(); pieces_of(l.text, kWhite, bpx, ps); }
    const float w = row_width(ps), pad = 10 * u, h = bpx * 1.45f;
    const float a = l.age > 2.5f ? (3.0f - l.age) / 0.5f : 1.0f;
    float cx = f.game_x0 + tag.x / 640.0f * gw;
    float bottom = f.game_y0 + tag.y / 480.0f * gh - 26 * u;
    cx = std::clamp(cx, f.game_x0 + w * 0.5f + pad + 8 * u, f.game_x1 - w * 0.5f - pad - 8 * u);
    bottom = std::clamp(bottom, f.game_y0 + h + 12 * u, f.game_y0 + 760 * u);   // never down on the HUD (stocks from about 800)
    const float x0 = cx - w * 0.5f - pad, x1 = cx + w * 0.5f + pad, y0 = bottom - h;
    const ImU32 rim = alpha(port_colour(l.colour), a);
    dl()->AddRectFilled(ImVec2(x0 - 2 * u, y0 - 2 * u), ImVec2(x1 + 2 * u, bottom + 2 * u), rim, 6 * u);
    dl()->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, bottom), alpha(IM_COL32(18, 26, 60, 240), a), alpha(IM_COL32(18, 26, 60, 240), a),
                                  alpha(IM_COL32(6, 9, 26, 245), a), alpha(IM_COL32(6, 9, 26, 245), a));
    dl()->AddTriangleFilled(ImVec2(cx - 9 * u, bottom + 1 * u), ImVec2(cx + 9 * u, bottom + 1 * u), ImVec2(cx, bottom + 12 * u), rim);
    draw_row(ps, cx - w * 0.5f, y0 + (h - bpx) * 0.5f - bpx * 0.05f, bpx, a);
  }
}

}  // namespace


// Melee's own Zelda/Sheik switch sits right of P1's card, where the chat line is, while P1 has Zelda (18) or Sheik
// (19) (owner 11-30, Furby's report): the line keeps its place across and stands just above the switch instead.
float sheik_lift(const Frame& f) {
  const int p1 = host::g_css_p1_fighter.load(std::memory_order_relaxed);
  return f.css && (p1 == 18 || p1 == 19) ? 81.0f : 0.0f;
}

// The voice icons on the Friends lobby's doors (owner 12-04, picks VM1 default and VM2): only players with voice on
// (their build said so; you when yours is on). Drawn to the owner's mockups (mu991/friends-mockups/voice1204.py) at
// their numbers, in pixels of the 1314 x 1080 picture: VM1 a round badge (radius 19, 3 px ring, dark fill) whose
// centre is 26 px in from the door's right and 26 px under its top, a 22 px speaker in it; VM2 a 34 x 38 chip, 44 px
// in from the door's right on its bottom strip, a 22 px mic. Green with arcs while they talk, red and crossed while
// muted here, white otherwise. Doors: the six-door select (a six-seat room) spans 88 + 192.2 n to 270 + 192.2 n from
// a top at 580 (measured on the mockup and on the game's own capture); the 4-door one 42.4 + 140.2 n to
// 175.8 + 140.2 n of 640, its top at 258 of 480.
void door_voice_icons(const Frame& f) {
  const host::voice::Settings vs = host::voice::settings();
  static const int test_talk = [] { const char* v = host::test_env::getenv("MELEE_TEST_VOICE_TALK"); return v ? std::atoi(v) : 0; }();
  static const int test_on = [] { const char* v = host::test_env::getenv("MELEE_TEST_VOICE_ON"); return v ? std::atoi(v) : 0; }();
  static const int test_six = [] { const char* v = host::test_env::getenv("MELEE_TEST_VOICE_SIX"); return v ? std::atoi(v) : 0; }();
  if ((!test_on && (!f.css || !f.many_doors)) || vs.door_icons == 2) return;   // hidden runs: MELEE_TEST_VOICE_ON=<port bits> on any select
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  const float u = gh / 1080.0f, mid = (f.game_x0 + f.game_x1) / 2, unit = f.wide ? gh * 4.0f / 3.0f / 640.0f : gw / 640.0f;
  // a point of the 1314 x 1080 picture (640 x 480 units scaled 2.053)
  auto X = [&](float x) { return mid + (x / 2.053125f - 320.0f) * unit; };
  auto Y = [&](float y) { return f.game_y0 + y * u; };
  const bool six = test_six != 0 || f.six_doors;
  const int doors = six ? 6 : 4;
  const int self = host::voice::local_player();
  const ImU32 kGreen = IM_COL32(88, 230, 120, 255), kRed = IM_COL32(240, 70, 70, 255), kWhite = IM_COL32(255, 255, 255, 255);
  for (int p = 0; p < doors; ++p) {
    const bool on = (test_on >> p) & 1 ? true : p == self ? vs.enabled : host::voice::voice_on(p);
    if (!on) continue;
    const bool talking = (test_talk >> p) & 1 ? true : p == self ? host::voice::sending() : host::voice::talking(p);
    const bool muted = p == self ? vs.muted : host::voice::muted(p);
    // the door's right edge and top, in picture pixels
    const float right = six ? 270.0f + 192.2f * p : (175.8f + 140.2f * p) * 2.053125f;
    const float top = six ? 580.0f : 258.0f * 2.25f;
    if (vs.door_icons == 0) {   // VM1
      const float cx = X(right - 26), cy = Y(top + 26), r = 19 * u;
      const ImU32 ring = talking ? kGreen : muted ? kRed : IM_COL32(220, 220, 230, 255);
      const ImU32 glyph = talking ? kGreen : kWhite;
      dl()->AddCircleFilled(ImVec2(cx, cy), r + 1.5f * u, IM_COL32(20, 20, 30, 230), 40);
      dl()->AddCircle(ImVec2(cx, cy), r, ring, 40, 3.0f * u);
      // the speaker, 22 px, its box from (cx - 13, cy - 11)
      const float s = 22 * u, x = cx - 13 * u, y = cy - 11 * u;
      dl()->AddRectFilled(ImVec2(x, y + s * 0.35f), ImVec2(x + s * 0.29f, y + s * 0.65f), glyph);
      const ImVec2 cone[4] = {ImVec2(x + s * 0.28f, y + s * 0.35f), ImVec2(x + s * 0.58f, y + s * 0.08f), ImVec2(x + s * 0.58f, y + s * 0.92f), ImVec2(x + s * 0.28f, y + s * 0.65f)};
      dl()->AddConvexPolyFilled(cone, 4, glyph);
      if (talking)
        for (int k = 0; k < 2; ++k) {
          const float pulse = k == 0 ? 1.0f : 0.55f + 0.45f * std::sin((float)f.time * 9.0f);
          dl()->PathArcTo(ImVec2(x + s * 0.55f, y + s * 0.5f), s * (0.28f + 0.2f * k), -0.873f, 0.873f, 12);
          dl()->PathStroke((glyph & 0x00FFFFFF) | ((ImU32)(255 * pulse) << 24), 0, 2.0f * u);
        }
      if (muted) {
        const float w = 3.0f * u;
        dl()->AddLine(ImVec2(x + s * 0.66f, y + s * 0.3f), ImVec2(x + s * 1.02f, y + s * 0.7f), kRed, w);
        dl()->AddLine(ImVec2(x + s * 0.66f, y + s * 0.7f), ImVec2(x + s * 1.02f, y + s * 0.3f), kRed, w);
      }
    } else {   // VM2: on the door's bottom strip
      const float bottom = six ? 944.0f : 427.0f * 2.25f;
      const float x0 = X(right - 44), y0 = Y(bottom), w = 34 * u, h = 38 * u;
      const ImU32 ring = talking ? kGreen : muted ? kRed : kWhite;
      dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), IM_COL32(16, 16, 24, 235), 8 * u);
      dl()->AddRect(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), ring, 8 * u, 0, 2.0f * u);
      const float s = 22 * u, mx = x0 + 7 * u, my = y0 + 6 * u, t = 2.0f * u;
      dl()->AddRectFilled(ImVec2(mx + s * 0.32f, my), ImVec2(mx + s * 0.68f, my + s * 0.62f), ring, s * 0.18f);
      dl()->PathArcTo(ImVec2(mx + s * 0.5f, my + s * 0.525f), s * 0.32f, 0.0f, 3.14159f, 14);
      dl()->PathStroke(ring, 0, t);
      dl()->AddLine(ImVec2(mx + s * 0.5f, my + s * 0.8f), ImVec2(mx + s * 0.5f, my + s * 0.95f), ring, t);
      if (muted) dl()->AddLine(ImVec2(mx + s * 0.1f, my + s * 0.05f), ImVec2(mx + s * 0.9f, my + s * 0.95f), kRed, 3.0f * u);
    }
  }
}

// The owner's pick KP2 (kick1204.py KP2r): the menu on another person's door, in PC1's look: rows on dark plates
// (10, 10, 14) with a grey edge, the selected row orange (255, 144, 0) with dark letters; Message, then for the host
// Promote and Kick. Its place, in the 1280 x 960 capture of the mockup (KP2r): right under the door's HMN tag, rows
// 38 px tall, 44 apart, the first at y 548 (six doors: door n's left edge 135 + 171.5 n, 158 wide).
void door_menu(const Frame& f) {
  const int door = f.menu_door, row = f.menu_row; const bool host = f.menu_host;
  if (!f.css || !f.many_doors || door < 0) return;
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  practice_menu::font_ensure();
  const float k = gh / 960.0f;   // the mockup's pixels
  auto X = [&](float x) { return f.game_x0 + (x - 64.0f * 1280.0f / 1440.0f) * k; };   // its picture 1168 wide from x 56
  auto Y = [&](float y) { return f.game_y0 + y * k; };
  // Doors measured on the game's own captures: six from x 135, 158 wide, 171.5 apart; four from x 135, 240 wide, 257.5 apart.
  const float left = f.six_doors ? 135.0f + 171.5f * door : 135.0f + 257.5f * door, w = f.six_doors ? 158.0f : 240.0f;
  if (f.menu_own) {   // PC1 / CM9v1: this player's own controller panel, inside the door above the name plate
    // The owner's finalized pick PC1, at the generator's own numbers (mu991/friends-mockups/more1204.py card(1) + rows(), a
    // 1280 x 960 capture of six doors, 158 wide): the door darkened to 25% over x+6..x+152, y 556..780; five rows at x+10
    // from y 566, 138 wide, 40 apart, 34 tall, radius 6, fill (26,22,34) with a 2 px (70,66,90) edge; the selected row
    // (255,144,0) with a (165,108,25) edge and dark letters; the name size 14 at +14, the value in gold right at -14.
    // Four doors (240 wide) take the same numbers scaled by the door's width.
    // Sixth row (owner 12-07): the eye, sit out and watch the room's match (picture in picture and warm up from its
    // window). Six rows fit the same panel at 36 apart, 30 tall.
    const char* const labels[6] = {"Profile", "Tap jump", "C-stick", "Shield", "Rumble", "Sit out & watch"};
    const std::string name = f.user_name.empty() ? std::string("You") : f.user_name;
    const char* const values[6] = {name.c_str(), f.own_tap_off ? "Off" : "On", f.own_tilt ? "Tilt" : "Smash", "R", f.own_rumble ? "On" : "Off", ""};
    const float sx = w / 158.0f;   // the mockup's door is 158 wide
    dl()->AddRectFilled(ImVec2(X(left + 6 * sx), Y(556)), ImVec2(X(left + 152 * sx), Y(780)), IM_COL32(0, 0, 0, 191));
    for (int r = 0; r < 6; ++r) {
      const float x0 = X(left + 10 * sx), x1 = X(left + (10 + 138) * sx);
      const float y0 = Y(564 + r * 36), y1 = Y(564 + r * 36 + 30);
      const bool on = r == row, dim = f.own_locked && (r == 1 || r == 2), eye = r == 5;
      dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(255, 144, 0, 255) : eye ? IM_COL32(40, 30, 64, 255) : IM_COL32(26, 22, 34, 255), 6 * k);
      dl()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(165, 108, 25, 255) : eye ? IM_COL32(139, 92, 246, 255) : IM_COL32(70, 66, 90, 255), 6 * k, 0, 2 * k);
      const float cy = (y0 + y1) / 2;
      const ImU32 dark = IM_COL32(20, 12, 6, 255);
      float lx = x0 + 14 * k;
      if (eye) {   // the eye: an almond outline and its pupil, Rivals 2's sit-out sign
        const ImU32 c = on ? dark : IM_COL32(205, 184, 255, 255);
        const float ex = x0 + 20 * k, ew = 9 * k, eh = 5.5f * k;
        dl()->PathClear();
        for (int i = 0; i <= 12; ++i) { const float t = 3.14159265f * i / 12; dl()->PathLineTo(ImVec2(ex - ew * std::cos(t), cy - eh * std::sin(t))); }
        for (int i = 1; i < 12; ++i) { const float t = 3.14159265f * i / 12; dl()->PathLineTo(ImVec2(ex + ew * std::cos(t), cy + eh * std::sin(t))); }
        dl()->PathStroke(c, ImDrawFlags_Closed, 1.6f * k);
        dl()->AddCircleFilled(ImVec2(ex, cy), 2.6f * k, c, 12);
        lx = ex + ew + 7 * k;
      }
      float px = 13 * k;
      const float need = (lx - x0) + practice_menu::text_width(px, labels[r]) + practice_menu::text_width(px, values[r]) + 20 * k;
      if (need > x1 - x0) px *= (x1 - x0) / need;
      practice_menu::text(dl(), lx, cy - px * 0.55f, px, on ? dark : dim ? IM_COL32(168, 175, 192, 255) : IM_COL32(255, 255, 255, 255),
                          labels[r], 0.0f, true);
      const float vw = practice_menu::text_width(px, values[r]);
      if (*values[r]) practice_menu::text(dl(), x1 - 14 * k - vw, cy - px * 0.55f, px, on ? dark : IM_COL32(248, 216, 28, 255), values[r], 0.0f, true);
    }
    return;
  }
  if (f.menu_kind == 2 || f.menu_kind == 3) {
    // The owner's IN1 / IN2 (more1204.py door_menu and IN2): the open door darkened to 25% (x+6..x+152, y 556..780); IN1 in
    // PC1's rows (x+10, y 566, 138 wide, 40 apart, 34 tall, size 13); IN2 a friend a row (50 apart, 44 tall), the name size 14
    // at +40 and the status size 11 under it (green online, orange in a match). Discord and Party wait for real backing.
    const float sx = w / 158.0f;
    dl()->AddRectFilled(ImVec2(X(left + 6 * sx), Y(556)), ImVec2(X(left + 152 * sx), Y(780)), IM_COL32(0, 0, 0, 191));
    const ImU32 dark = IM_COL32(20, 12, 6, 255);
    if (f.menu_kind == 2) {
      const char* const names2[2] = {"YouGame friend", "Invite link"};
      for (int r = 0; r < 2; ++r) {
        const float x0 = X(left + 10 * sx), x1 = X(left + 148 * sx), y0 = Y(566 + r * 40), y1 = Y(566 + r * 40 + 34);
        const bool on = r == row;
        dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(255, 144, 0, 255) : IM_COL32(26, 22, 34, 255), 6 * k);
        dl()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(165, 108, 25, 255) : IM_COL32(70, 66, 90, 255), 6 * k, 0, 2 * k);
        float px = 13 * k; const float need = practice_menu::text_width(px, names2[r]) + 28 * k; if (need > x1 - x0) px *= (x1 - x0) / need;
        practice_menu::text(dl(), x0 + 14 * k, (y0 + y1) / 2 - px * 0.55f, px, on ? dark : IM_COL32(255, 255, 255, 255), names2[r], 0.0f, true);
      }
    } else {
      for (int r = 0; r < (int)f.invite_friends.size() && r < 4; ++r) {
        const float x0 = X(left + 10 * sx), x1 = X(left + 148 * sx), y0 = Y(566 + r * 50), y1 = Y(566 + r * 50 + 44);
        const bool on = r == row;
        dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(255, 144, 0, 255) : IM_COL32(26, 22, 34, 255), 6 * k);
        dl()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(165, 108, 25, 255) : IM_COL32(70, 66, 90, 255), 6 * k, 0, 2 * k);
        const bool busy = f.invite_friends[r].second == "In a match";
        practice_menu::text(dl(), x0 + 12 * k, y0 + 4 * k, 14 * k, on ? dark : IM_COL32(255, 255, 255, 255), f.invite_friends[r].first.c_str(), 0.0f, true);
        practice_menu::text(dl(), x0 + 12 * k, y0 + 23 * k, 11 * k, on ? IM_COL32(60, 30, 0, 255) : busy ? IM_COL32(255, 190, 90, 255) : IM_COL32(150, 230, 150, 255),
                            f.invite_friends[r].second.c_str(), 0.0f, true);
      }
    }
    return;
  }
  // owner 12-04 "disable what isn't working yet": no Promote until YouGame's rooms can give host
  const char* const names[2] = {"Message", "Kick"};
  const int rows = host ? 2 : 1;
  // 12-06, side by side with KP2r: PC1's rows (x+10, 138 wide of a 158 door, 34 tall, 40 apart from y 566 under the HMN
  // tag, radius 6, (26,22,34) with a (70,66,90) edge), the words size 14 from the row's left, as the owner's own card
  const float sx = w / 158.0f;
  for (int r = 0; r < rows; ++r) {
    const float x0 = X(left + 10 * sx), x1 = X(left + 148 * sx), y0 = Y(566 + r * 40), y1 = Y(566 + r * 40 + 34);
    const bool on = r == row;
    dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(255, 144, 0, 255) : IM_COL32(26, 22, 34, 255), 6 * k);
    dl()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(165, 108, 25, 255) : IM_COL32(70, 66, 90, 255), 6 * k, 0, 2 * k);
    const float px = 14 * k;
    practice_menu::text(dl(), x0 + 14 * k, (y0 + y1) / 2 - px * 0.55f, px, on ? IM_COL32(20, 12, 6, 255) : IM_COL32(255, 255, 255, 255),
                        names[r], 0.0f, true);
  }
}

// The owner's pick LS2 (1280 x 960 of its mockup): a black panel with a white rounded edge over the select (x 215-1065,
// y 199-764), "Lobby settings" in gold, two columns Room (x 246-630) and Match (x 651-1036) under grey headers, rows
// 32 tall and 42 apart from y 316: a dark plate with a grey edge, the name in white on the left, the value in gold on the
// right; the row the cursor is on orange with dark letters and arrows round its value. Only what the room really has.
// "Ready" across a locked-in player's card (owner 12-05: "I like how Brawl Online shows Ready on the player card"): big
// white letters with a dark outline on a soft dark band across the portrait's middle (1280 x 960: y 640 to 712).
// The owner's pick PZ2 (lobby1203.py z_box(2)): on this player's own door's bottom box, a purple Z pill (96,84,236), 30 x 18,
// radius 9, a white "Z" size 15, 8 px, then "Controls" size 18 in gold; the pair centred in the box (141,844)-(290,878) of
// the six-door capture (door 0 at x 135, 158 wide; the box is the door's x+6..x+155). Four doors scale by width.
void own_door_mark(const Frame& f) {
  if (!f.css || !f.many_doors || f.own_door < 0) return;
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  practice_menu::font_ensure();
  const float k = gh / 960.0f;
  auto X = [&](float x) { return f.game_x0 + (x - 64.0f * 1280.0f / 1440.0f) * k; };
  auto Y = [&](float y) { return f.game_y0 + y * k; };
  const int door = f.own_door;
  // owner 12-05 (text in its box, measured on 1440 x 1080 captures, textcheck/check.py): this overlay's Y() drew 17 px over
  // the doors' bars (the select's picture starts 15.6 of these units above game_y0's line), the four doors' box under the
  // name plate is y 837..868 here (the bars' 844..878 is the six doors'), and the doors are 259.5 apart from 133.7 (six: 174 from 131.6; 171.5 drew door 6's bar 10 px left)
  const float left = f.six_doors ? 131.6f + 174.0f * door : 133.7f + 259.5f * door, w = f.six_doors ? 158.0f : 240.0f;
  const float bx0 = X(left + 6 * w / 158.0f), bx1 = X(left + 155 * w / 158.0f);
  const float by0 = Y((f.six_doors ? 844.0f : 836.9f) + 15.6f), by1 = Y((f.six_doors ? 878.0f : 867.9f) + 15.6f);
  // six doors: 0.9 the size, so the pair keeps 4 px inside its 152 px bar (at full size: 3 px)
  const float s6 = f.six_doors ? 0.9f : 1.0f;
  const float px = 18 * k * s6, zp = 15 * k * s6, pw = 30 * k * s6, ph = 18 * k * s6, gap = 8 * k * s6;
  const float tw = practice_menu::text_width(px, "Controls");
  // the letters draw 12 px wider than text_width says (bold): the pair's middle measured 7 px right of the box's
  const float total = pw + gap + tw + (f.six_doors ? 5.0f : 12.4f) * k * s6, sx = (bx0 + bx1) / 2 - total / 2, cy = (by0 + by1) / 2;
  dl()->AddRectFilled(ImVec2(sx, cy - ph / 2), ImVec2(sx + pw, cy + ph / 2), IM_COL32(96, 84, 236, 255), 9 * k);
  const float zw = practice_menu::text_width(zp, "Z");
  practice_menu::text(dl(), sx + pw / 2 - zw / 2, cy - zp * 0.55f, zp, IM_COL32(235, 235, 245, 255), "Z", 0.0f, false);
  practice_menu::text(dl(), sx + pw + gap, cy - px * 0.55f, px, IM_COL32(248, 216, 28, 255), "Controls", 0.0f, true);
}

// The owner's pick IV2 (lobby1203.py iv2 + bar_box): every open door's bottom bar the same dark bar, "Invite" centred, size 20,
// white; the bar is the door's x+6..x+W-6, y 845..876 of the 1280 x 960 capture.
void open_door_bars(const Frame& f) {
  if (!f.css || !f.many_doors || !f.open_doors) return;
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  practice_menu::font_ensure();
  const float k = gh / 960.0f;
  auto X = [&](float x) { return f.game_x0 + (x - 64.0f * 1280.0f / 1440.0f) * k; };
  auto Y = [&](float y) { return f.game_y0 + y * k; };
  for (int door = 0; door < (f.six_doors ? 6 : 4); ++door) {
    if (!(f.open_doors & (1u << door)) || (f.menu_door == door)) continue;
    // owner 12-05: on the bar's middle (as own_door_mark: 15.6 units lower, the four doors' box and spacing)
    const float left = f.six_doors ? 131.6f + 174.0f * door : 133.7f + 259.5f * door, w = f.six_doors ? 158.0f : 240.0f;
    const float x0 = X(left + 6), x1 = X(left + w - 6);
    const float y0 = Y((f.six_doors ? 845.0f : 836.9f) + 15.6f), y1 = Y((f.six_doors ? 876.0f : 867.9f) + 15.6f);
    dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(16, 16, 22, 255), 3 * k);
    const float px = 20 * k, tw = practice_menu::text_width(px, "Invite");
    practice_menu::text(dl(), (x0 + x1) / 2 - tw / 2, (y0 + y1) / 2 - px * 0.55f, px, IM_COL32(255, 255, 255, 255), "Invite", 0.0f, true);
  }
}

void door_ready(const Frame& f) {
  if (!f.css || !f.many_doors || !f.door_ready) return;
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  practice_menu::font_ensure();
  const float k = gh / 960.0f;
  auto X = [&](float x) { return f.game_x0 + (x - 64.0f * 1280.0f / 1440.0f) * k; };
  auto Y = [&](float y) { return f.game_y0 + y * k; };
  for (int door = 0; door < (f.six_doors ? 6 : 4); ++door) {
    if (!(f.door_ready & (1u << door)) || (f.menu_own && f.menu_door == door)) continue;
    const float left = f.six_doors ? 135.0f + 171.5f * door : 135.0f + 257.5f * door, w = f.six_doors ? 158.0f : 240.0f;
    const float x0 = X(left + 4), x1 = X(left + w - 4), y0 = Y(640), y1 = Y(712);
    dl()->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                  IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    dl()->AddRectFilled(ImVec2(x0, y0 + 8 * k), ImVec2(x1, y1 - 8 * k), IM_COL32(0, 0, 0, 120));
    const float px = (f.six_doors ? 34.0f : 44.0f) * k, tw = practice_menu::text_width(px, "Ready");
    const float tx = (x0 + x1) / 2 - tw / 2, ty = (y0 + y1) / 2 - px / 2;
    for (int o = 0; o < 8; ++o) {   // the outline
      const float dx = (o % 3 - 1) * 2.5f * k, dy = (o / 3 - 1) * 2.5f * k;
      if (dx == 0 && dy == 0) continue;
      practice_menu::text(dl(), tx + dx, ty + dy, px, IM_COL32(20, 24, 40, 255), "Ready", 0.0f, false);
    }
    practice_menu::text(dl(), tx, ty, px, IM_COL32(255, 255, 255, 255), "Ready", 0.0f, false);
  }
}

// The owner's pick VR3 (1440 x 1080 of its mockup, the picture 1314 wide from x 63): two tabs in the Rules screen's
// header, Rules (x 968-1084) and Room (x 1090-1209), y 169-210, white words; the one L / R goes to is red (200,60,40),
// the other a dark wine (60,30,40). On the Lobby settings panel the same pair, Rules the red one there.
static void rules_tabs(const Frame& f, float x0, float y0, float k, bool to_room) {
  const char* const names[2] = {"Rules", "Room"};
  const float w[2] = {116, 119}, gap = 6, h = 41;
  float x = x0;
  for (int i = 0; i < 2; ++i) {
    const bool red = (i == 1) == to_room;
    dl()->AddRectFilled(ImVec2(x, y0), ImVec2(x + w[i] * k, y0 + h * k), red ? IM_COL32(200, 60, 40, 255) : IM_COL32(60, 30, 40, 255), 6 * k);
    const float px = 27 * k, tw = practice_menu::text_width(px, names[i]);
    practice_menu::text(dl(), x + (w[i] * k - tw) / 2, y0 + (h * k - px) / 2, px, IM_COL32(255, 255, 255, 255), names[i], 0.0f, true);
    x += (w[i] + gap) * k;
  }
}

void settings_panel(const Frame& f) {
  if (f.settings_open && f.settings[0] == 2) {   // VR3: the host's Rules screen in a room
    const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
    if (gw < 100 || gh < 100) return;
    practice_menu::font_ensure();
    const float k = gh / 1080.0f;
    rules_tabs(f, f.game_x0 + (968 - 63) * k, f.game_y0 + 169 * k, k, true);
    return;
  }
  if (!f.css || !f.many_doors || !f.settings_open) return;
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  practice_menu::font_ensure();
  const float k = gh / 960.0f;
  auto X = [&](float x) { return f.game_x0 + (x - 64.0f * 1280.0f / 1440.0f) * k; };
  auto Y = [&](float y) { return f.game_y0 + y * k; };
  const unsigned char* s = f.settings;   // cell, teams, time, stocks, minutes, items, seats, mode bits
  const int cell = s[1];
  const bool teams = s[2] != 0, time = s[3] != 0;
  const unsigned mode = s[8];
  static const char* const freq[5] = {"Very low", "Low", "Medium", "High", "Very high"};
  char limit[8], count[16];
  std::snprintf(limit, sizeof limit, "%u", (unsigned)s[7]);
  if (time) std::snprintf(count, sizeof count, "%u min", (unsigned)s[5]); else std::snprintf(count, sizeof count, "%u", (unsigned)s[4]);
  const char* mode_text = (mode & 0x10) ? "Squad Strike" : (mode & 0x80) ? "MeleeVS" : teams ? "Teams" : "Free-for-all";
  const char* items = s[6] == 0xFE ? "Host's" : s[6] == 0xFF ? "Off" : s[6] <= 4 ? freq[s[6]] : "Off";
  struct Row { const char* name; const char* value; bool edit; };
  const Row rows[5] = {{"Privacy", f.settings_public ? "Public" : "Friends", false},
                       {"Room limit", limit, false},
                       {"Mode", mode_text, f.settings_host && !(mode & 0x90)},
                       {time ? "Time" : "Stocks", count, f.settings_host && !(mode & 0x90)},
                       {"Items", items, f.settings_host && !(mode & 0x90)}};
  // the panel: as tall as its rows (12-06: the mockup's rows the room has; the rows it lacks are left out, not left as
  // empty space), the footer 38 under the last row, the edge 40 under the footer
  const float bottom = 316 + 2 * 42 + 32 + 38 + 18 + 40;
  dl()->AddRectFilled(ImVec2(X(215), Y(199)), ImVec2(X(1065), Y(bottom)), IM_COL32(0, 0, 0, 240), 14 * k);
  dl()->AddRect(ImVec2(X(215), Y(199)), ImVec2(X(1065), Y(bottom)), IM_COL32(255, 255, 255, 255), 14 * k, 0, 4 * k);
  {
    const float px = 32 * k, tw = practice_menu::text_width(px, "Lobby settings");
    practice_menu::text(dl(), (X(215) + X(1065)) / 2 - tw / 2, Y(212), px, IM_COL32(255, 210, 60, 255), "Lobby settings", 0.0f, true);
  }
  const float hx[2] = {438, 843};
  const char* const heads[2] = {"Room", "Match"};
  for (int c = 0; c < 2; ++c) {
    const float px = 22 * k, tw = practice_menu::text_width(px, heads[c]);
    practice_menu::text(dl(), X(hx[c]) - tw / 2, Y(262), px, IM_COL32(200, 200, 205, 255), heads[c], 0.0f, true);
  }
  for (int r = 0; r < 5; ++r) {
    const int col = r < 3 ? 0 : 1, line = r < 3 ? r : r - 3;
    const float x0 = X(col ? 651 : 246), x1 = X(col ? 1036 : 630), y0 = Y(316 + line * 42), y1 = Y(316 + line * 42 + 32);
    const bool on = r == cell;
    const ImU32 orange = IM_COL32(255, 144, 0, 255);
    dl()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), on ? orange : IM_COL32(10, 10, 14, 255), 3 * k);
    dl()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), on ? IM_COL32(255, 190, 90, 255) : IM_COL32(120, 120, 128, 255), 3 * k, 0, 1.5f * k);
    const float px = 20 * k, cy = (y0 + y1) / 2;
    practice_menu::text(dl(), x0 + 12 * k, cy - px / 2, px, on ? IM_COL32(24, 14, 4, 255) : IM_COL32(255, 255, 255, 255), rows[r].name, 0.0f, true);
    char v[40];
    if (on && rows[r].edit) std::snprintf(v, sizeof v, "<  %s  >", rows[r].value); else std::snprintf(v, sizeof v, "%s", rows[r].value);
    const float vw = practice_menu::text_width(px, v);
    const ImU32 vc = on ? IM_COL32(24, 14, 4, 255) : rows[r].edit || !f.settings_host ? IM_COL32(255, 210, 60, 255) : IM_COL32(200, 170, 80, 255);
    practice_menu::text(dl(), x1 - 12 * k - vw, cy - px / 2, px, vc, v, 0.0f, true);
  }
  {
    const bool tabs = f.settings_host && !(mode & 0x90);   // VR3: the host's Rules tab, L / R
    if (tabs) rules_tabs(f, X(812), Y(212), k * 960.0f / 1080.0f, false);
    const char* foot = tabs ? "Left  Right  change     L / R  Rules     B  close"
                     : f.settings_host ? "Left  Right  change        B  close" : "The host sets these        B  close";
    const float px = 18 * k, tw = practice_menu::text_width(px, foot);
    practice_menu::text(dl(), (X(215) + X(1065)) / 2 - tw / 2, Y(316 + 2 * 42 + 32 + 38), px, IM_COL32(170, 170, 178, 255), foot, 0.0f, true);
  }
}

void frame(const Frame& f) {
  const chat::View v = chat::view();
  const float gw = f.game_x1 - f.game_x0, gh = f.game_y1 - f.game_y0;
  if (gw < 100 || gh < 100) return;
  const float u = gh / 1080.0f;
  // The select's "User <name>" block is the game's own on YouGame selects too (1.0.40 on): never drawn here.
  if (f.css && !v.settings.css_show) return;   // the player hid chat on the select
  if (v.settings.mode == chat::kOff) return;
  if (!chat::hud_shows(chat::kHudChat)) return;   // Settings > Online > Online HUD (owner 12-04)
  // No chat yet (nobody connected): nothing at all (owner 11-30: no "Chat opens when you're matched" line).
  if (!v.available && v.typers.empty()) return;
  practice_menu::font_ensure();
  const float size_k = v.settings.feed_size == 0 ? 0.86f : v.settings.feed_size == 2 ? 1.22f : 1.0f;
  const float px = 19.0f * u * size_k;
  // The captures the layout was measured on: 1440x1080 with the picture 1314 wide from x 63.
  const auto X = [&](float x) { return f.game_x0 + (x - 63.0f) * gw / 1314.0f; };
  const auto Y = [&](float y) { return f.game_y0 + y * u; };
  const float bar = f.game_x0;              // the black bar left of the picture
  const bool bars = bar >= 180.0f * u;      // wide enough for the side bar (16:9 and wider)
  const float plate_h = std::max(px * 2.0f, 40.0f * u);
  Block b{};
  b.plate_h = plate_h;

  // Where: the select, or a match (and the results, watching: the match's places).
  int place = 0;   // 0 under the name, 1 side bar, 2 bottom drawer, 3 corner, 4 top right
  if (f.css) {
    place = v.settings.css_place == 1 ? 1 : v.settings.css_place == 2 ? 2 : (v.local_players > 1 || f.many_doors ? 1 : 0);
    if (place == 1 && !bars) place = 2;
  } else {
    const int pos = v.settings.feed_position;
    const bool crowded = v.match_players > 2;
    place = pos == 5 ? 5 : pos == 1 ? 3 : pos == 2 ? 1 : pos == 3 ? 4 : pos == 4 ? 2 : (crowded ? 1 : 3);
    if (place == 1 && !bars) place = 4;
  }
  switch (place) {
    case 0: {   // under "User <name>", the input at the card's foot (True 16:9: from the select's middle, as above)
      b.x0 = f.wide ? f.game_x0 + gw * 0.5f + (508.0f - 720.0f) * u : X(508);
      b.x1 = f.wide ? f.game_x0 + gw * 0.5f + (835.0f - 720.0f) * u : X(835);
      b.top = Y(f.ranked ? 852 : 690);
      b.bottom = Y(1008 - sheik_lift(f));
      b.plate_h = Y(1008) - Y(961);
      b.most = 8;
      b.rest_drop = 18.0f * u;   // the last line's letters end on the card's bottom edge (owner 11-29, measured)
      break;
    }
    case 1: {   // the bar left of the picture: the lines straight on the black, the input line under them
      const float in = 14 * u;
      b.x0 = in; b.x1 = bar - in; b.top = Y(80); b.bottom = Y(1000);
      b.most = 14;
      break;
    }
    case 2: {   // the drawer at the very bottom, under the name plates, only while typing
      if (v.typers.empty()) {
        // Closed: the newest line fades along the bottom edge for a while.
        const auto last = shown_lines(v, false, 1);
        // owner 12-05: on the Friends room's doors the bottom edge is the grey strip with the room's help line: the
        // newest line fades in the clear band over the logo instead (top left, clear of the UCF label), never over it
        if (f.many_doors) feed_up(last, X(85), X(700), Y(54), Y(6), px * 0.95f, false);
        else feed_up(last, X(85), X(1355), Y(1072), Y(990), px * 0.95f, false);
        return;
      }
      // 12-06: on the Friends room's doors the grey help strip (y 1032 on) stays clear: the drawer ends 6 above it
      const float y0 = f.many_doors ? Y(912) : Y(962), y1 = f.many_doors ? Y(1026) : f.game_y1;
      dl()->AddRectFilledMultiColor(ImVec2(f.game_x0, y0), ImVec2(f.game_x1, y1), IM_COL32(10, 14, 36, 235), IM_COL32(10, 14, 36, 235),
                                    IM_COL32(4, 6, 18, 247), IM_COL32(4, 6, 18, 247));
      dl()->AddRectFilled(ImVec2(f.game_x0, y0), ImVec2(f.game_x1, y0 + 3 * u), IM_COL32(163, 167, 176, 255));
      b.x0 = X(85); b.x1 = X(1355); b.top = y0 + 6 * u; b.bottom = y1 - 6 * u;
      b.most = 2;
      break;
    }
    case 3: {   // the very bottom-right corner (N1: the plate x 846..1350 here, its foot at y 1048)
      b.x0 = X(860); b.x1 = X(1336); b.top = Y(560); b.bottom = Y(1048);
      b.right = true;
      b.most = 4;
      b.quiet_plate = true;
      break;
    }
    case 5: {   // where the player dragged it: its bottom right corner there, the corner block's size
      const float w = X(1336) - X(860), h = Y(1048) - Y(560);
      b.x1 = f.game_x0 + v.settings.feed_x * gw; b.x0 = b.x1 - w;
      b.bottom = f.game_y0 + v.settings.feed_y * gh; b.top = b.bottom - h;
      b.right = true;
      b.most = 4;
      b.quiet_plate = true;
      break;
    }
    default: {   // top right under the timer row
      b.x0 = X(880); b.x1 = X(1340); b.top = Y(190); b.bottom = Y(470);
      b.right = true;
      b.most = 4;
      b.quiet_plate = true;
      // The input line goes under the lines here: drawn by the block at its bottom.
      break;
    }
  }
  b.panel = !f.css && v.settings.feed_bg == 1;
  draw_block(v, b, u, px, f.time);
  if (!f.css && place != 2) drag(v, f, b, gw, gh);
  bubbles(v, f, u, px);
}

}  // namespace chat_overlay
