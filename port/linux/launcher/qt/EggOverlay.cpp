// SPDX-License-Identifier: GPL-2.0-or-later
// A port of port/app/launcher_egg.cpp: the same constants, motion, sling and pictures; QPainter in place of GDI+.
#include "EggOverlay.h"
#include "../../../runtime/gx/walter_egg.h"
#include "../../../runtime/gx/walter_egg_picture.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace walter_egg;

namespace {
constexpr double kStepsPerSecond = 60.0, kSpinFade = 30.0, kWallGrip = 0.45, kMaxSpin = 25.0, kCornerSpin = 9.0, kSlingSpin = 12.0;
constexpr size_t kMaxFaces = 200;
constexpr float kFaceSize[2] = {0.17f, 0.14f};   // of the launcher's height: Bailey, Walter
constexpr int kUpscale = 4, kGlowPad = 48;
const QColor kGlow[] = {{255, 70, 110, 240}, {255, 150, 40, 240}, {255, 225, 60, 240}, {70, 235, 120, 240},
                        {50, 205, 255, 240}, {125, 120, 255, 240}, {230, 100, 255, 240}};

struct Face {
  int which = 0;
  Launch path; double t = 0; float box_w = 0, box_h = 0; long long last_step = 0; int bounces = 0;
  double squash_x_at = -1, squash_y_at = -1, pop_at = -1, slung_at = -1; float slung_power = 0;
  double turn = 0, spin = 0, held = 0; bool grabbed = false; float grab_dx = 0, grab_dy = 0;
  Rng rng; float size = 0, x = 0, y = 0, scale_x = 1, scale_y = 1;
};

double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double step_length(float h) { return std::max(1.0, (double)h / 0.8 / 60.0 * 0.22); }
double velocity_x(const Launch& l, double t) { const long long k = wall_index(l.x0 + l.vx * t, l.w); const double v = (k % 2 == 0) ? l.vx : -l.vx; return l.mirror_x ? -v : v; }
double velocity_y(const Launch& l, double t) { const long long k = wall_index(l.y0 + l.vy * t, l.h); const double v = (k % 2 == 0) ? l.vy : -l.vy; return l.mirror_y ? -v : v; }
void new_launch(Face& f, float w, float h, double from_x, double from_y) {
  f.path = launch(w, h, step_length(h), f.rng.next() % 5 == 0, f.rng, from_x, from_y);   // about one in five aims at a corner
  f.box_w = w; f.box_h = h; f.t = 0; f.last_step = 0;
}

// The picture enlarged four times by Catmull-Rom (as the character select does), and its outline: the shape blurred by
// three box passes, then strong near the edge. Both premultiplied ARGB.
void build_pictures(int which, QImage* face_out, QImage* glow_out) {
  const uint32_t* runs = which == 1 ? kPictureWalter : kPictureBailey;
  const uint32_t run_count = which == 1 ? kPictureWalterRuns : kPictureBaileyRuns;
  const int n = kPictureSize, m = kPictureSize * kUpscale, gm = m + 2 * kGlowPad;
  std::vector<float> src((size_t)n * n * 4, 0.0f);
  size_t at = 0;
  for (uint32_t i = 0; i + 1 < run_count * 2 && at < (size_t)n * n; i += 2)
    for (uint32_t k = 0; k < runs[i] && at < (size_t)n * n; ++k, ++at) {
      const uint32_t px = runs[i + 1]; const float a = (float)(px >> 24) / 255.0f;
      src[at * 4 + 0] = (float)(px & 0xFF) / 255.0f * a; src[at * 4 + 1] = (float)((px >> 8) & 0xFF) / 255.0f * a;
      src[at * 4 + 2] = (float)((px >> 16) & 0xFF) / 255.0f * a; src[at * 4 + 3] = a;
    }
  std::vector<int> tap((size_t)m * 4); std::vector<float> weight((size_t)m * 4);
  for (int o = 0; o < m; ++o) {
    const float pos = ((float)o + 0.5f) / (float)kUpscale - 0.5f; const int base = (int)std::floor(pos); const float t = pos - (float)base;
    const float w[4] = {((-t + 2.0f) * t - 1.0f) * t * 0.5f, ((3.0f * t - 5.0f) * t * t + 2.0f) * 0.5f, ((-3.0f * t + 4.0f) * t + 1.0f) * t * 0.5f, (t - 1.0f) * t * t * 0.5f};
    for (int k = 0; k < 4; ++k) { tap[(size_t)o * 4 + k] = std::clamp(base - 1 + k, 0, n - 1); weight[(size_t)o * 4 + k] = w[k]; }
  }
  std::vector<float> wide((size_t)m * n * 4);
  for (int y = 0; y < n; ++y) for (int x = 0; x < m; ++x) for (int c = 0; c < 4; ++c) {
    float v = 0; for (int k = 0; k < 4; ++k) v += weight[(size_t)x * 4 + k] * src[((size_t)y * n + tap[(size_t)x * 4 + k]) * 4 + c];
    wide[((size_t)y * m + x) * 4 + c] = v;
  }
  QImage face(m, m, QImage::Format_ARGB32_Premultiplied);
  std::vector<float> shape((size_t)gm * gm, 0.0f), pass((size_t)gm * gm, 0.0f);
  for (int y = 0; y < m; ++y) {
    auto* row = reinterpret_cast<uint32_t*>(face.scanLine(y));
    for (int x = 0; x < m; ++x) {
      float v[4] = {0, 0, 0, 0};
      for (int k = 0; k < 4; ++k) for (int c = 0; c < 4; ++c) v[c] += weight[(size_t)y * 4 + k] * wide[((size_t)tap[(size_t)y * 4 + k] * m + x) * 4 + c];
      const float a = std::clamp(v[3], 0.0f, 1.0f);
      const auto ch = [a](float pm) { return (uint32_t)(std::clamp(pm, 0.0f, a) * 255.0f + 0.5f); };
      row[x] = a > 0.004f ? ((uint32_t)(a * 255.0f + 0.5f) << 24 | ch(v[0]) << 16 | ch(v[1]) << 8 | ch(v[2])) : 0;
      shape[(size_t)(y + kGlowPad) * gm + (x + kGlowPad)] = a;
    }
  }
  constexpr int kRadius = 9;
  for (int round = 0; round < 3; ++round) {
    for (int y = 0; y < gm; ++y) {
      float sum = 0; for (int x = -kRadius; x <= kRadius; ++x) sum += shape[(size_t)y * gm + std::clamp(x, 0, gm - 1)];
      for (int x = 0; x < gm; ++x) { pass[(size_t)y * gm + x] = sum / (float)(2 * kRadius + 1);
        sum += shape[(size_t)y * gm + std::min(x + kRadius + 1, gm - 1)] - shape[(size_t)y * gm + std::max(x - kRadius, 0)]; }
    }
    for (int x = 0; x < gm; ++x) {
      float sum = 0; for (int y = -kRadius; y <= kRadius; ++y) sum += pass[(size_t)std::clamp(y, 0, gm - 1) * gm + x];
      for (int y = 0; y < gm; ++y) { shape[(size_t)y * gm + x] = sum / (float)(2 * kRadius + 1);
        sum += pass[(size_t)std::min(y + kRadius + 1, gm - 1) * gm + x] - pass[(size_t)std::max(y - kRadius, 0) * gm + x]; }
    }
  }
  QImage glow(gm, gm, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < gm; ++y) {
    auto* row = reinterpret_cast<uint32_t*>(glow.scanLine(y));
    for (int x = 0; x < gm; ++x) { const uint32_t a = (uint32_t)(std::clamp(shape[(size_t)y * gm + x] * 2.6f, 0.0f, 1.0f) * 255.0f + 0.5f); row[x] = a << 24 | a << 16 | a << 8 | a; }
  }
  *face_out = face;
  *glow_out = glow;
}
}  // namespace

struct EggOverlay::State {
  std::vector<Face> faces;
  Detector keys, pad;
  uint16_t key_bits = 0;
  double flash_at = -10, last = 0;
  uint64_t serial = 0;
  int grabbed = -1; QPointF grab_at, drag_at;
  QImage face_big[2], glow_big[2], face_sized[2], glow_sized[2][7];
  int sized_for[2] = {0, 0};

  void size_pictures(int which, int size) {
    if (sized_for[which] == size && !face_sized[which].isNull()) return;
    if (face_big[which].isNull()) build_pictures(which, &face_big[which], &glow_big[which]);
    sized_for[which] = size;
    face_sized[which] = face_big[which].scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int gsize = (int)std::lround(size * (1.0 + 2.0 * kGlowPad / (double)(kPictureSize * kUpscale)));
    const QImage white = glow_big[which].scaled(gsize, gsize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int c = 0; c < 7; ++c) {   // the white shape tinted to the wall's colour (and its alpha)
      QImage g = white;
      const QColor k = kGlow[c];
      for (int y = 0; y < g.height(); ++y) {
        auto* row = reinterpret_cast<uint32_t*>(g.scanLine(y));
        for (int x = 0; x < g.width(); ++x) {
          const uint32_t a = row[x] >> 24;
          if (!a) continue;
          const uint32_t na = a * k.alpha() / 255;
          row[x] = na << 24 | (na * k.red() / 255) << 16 | (na * k.green() / 255) << 8 | (na * k.blue() / 255);
        }
      }
      glow_sized[which][c] = g;
    }
  }
};

EggOverlay::EggOverlay(QWidget* window) : QWidget(window), s_(std::make_unique<State>()), window_(window) {
  setAttribute(Qt::WA_TransparentForMouseEvents);   // clicks on a face are taken in eventFilter, the rest go through
  setAttribute(Qt::WA_NoSystemBackground);
  setFocusPolicy(Qt::NoFocus);
  hide();
  qApp->installEventFilter(this);
  connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
  timer_.start(16);
  // Test runs: "walter,bailey,..." sends those faces at start (as Windows' MELEE_LAUNCHER_TEST_EGG).
  if (const char* t = std::getenv("MELEE_LAUNCHER_TEST_EGG"))
    for (const char* q = t; *q;) {
      send(std::strncmp(q, "walter", 6) == 0 ? 1 : 0);
      const char* c = std::strchr(q, ',');
      if (!c) break;
      q = c + 1;
    }
}
EggOverlay::~EggOverlay() { qApp->removeEventFilter(this); }

int EggOverlay::faces() const { return int(s_->faces.size()); }
void EggOverlay::clear() { s_->faces.clear(); s_->grabbed = -1; hide(); }
void EggOverlay::feed_pad(uint16_t buttons) {
  if (const int code = s_->pad.feed(buttons)) send(code == kWalter ? 1 : 0);
}

void EggOverlay::send(int which) {
  auto& S = *s_;
  if (S.faces.size() >= kMaxFaces) {
    auto oldest = std::find_if(S.faces.begin(), S.faces.end(), [](const Face& f) { return !f.grabbed; });
    S.faces.erase(oldest == S.faces.end() ? S.faces.begin() : oldest);
    S.grabbed = -1;
  }
  const float gw = (float)window_->width(), gh = (float)window_->height();
  Face f; f.which = which;
  uint64_t seed = (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count() + 0x9E3779B97F4A7C15ull * ++S.serial;
  seed = (seed ^ (seed >> 30)) * 0xBF58476D1CE4E5B9ull; seed = (seed ^ (seed >> 27)) * 0x94D049BB133111EBull;
  f.rng.s = (seed ^ (seed >> 31)) | 1;
  f.size = std::round(gh * kFaceSize[which]);
  f.spin = ((f.rng.next() & 1) ? 1.0 : -1.0) * (1.0 + 1.5 * f.rng.unit());
  new_launch(f, gw - f.size, gh - f.size, -1, -1);
  S.faces.push_back(f);
}

namespace {
void move_face(Face& f, float gw, float gh, double now, double dt, double& flash_at) {
  f.size = std::round(gh * kFaceSize[f.which]);
  const float size = f.size, w = gw - size, h = gh - size;
  if (f.grabbed) { f.held += dt; return; }
  const double clock = now - f.held;
  if (std::abs(w - f.box_w) > 0.5f || std::abs(h - f.box_h) > 0.5f) {   // the launcher changed size: carry on from the same spot
    const double px = f.path.x(f.t) / std::max(1.0, f.path.w) * w, py = f.path.y(f.t) / std::max(1.0, f.path.h) * h;
    new_launch(f, w, h, std::clamp(px, 0.0, (double)w), std::clamp(py, 0.0, (double)h));
  }
  double pace = 1.0;
  if (f.slung_at >= 0) pace += 9.0 * f.slung_power * std::exp(-(clock - f.slung_at) / 1.1);
  f.t += dt * kStepsPerSecond * pace;
  const double radius = std::max(1.0, 0.5 * (double)size), per_second = kStepsPerSecond * pace;
  const auto grip = [&](double rolling) { f.spin += kWallGrip * (rolling - f.spin); };
  const long long step = (long long)std::floor(f.t);
  for (long long s = f.last_step + 1; s <= step; ++s) {
    f.last_step = s;
    const int hit = f.path.hits(s);
    if (!hit) continue;
    ++f.bounces;
    if (hit & 1) f.squash_x_at = clock;
    if (hit & 2) f.squash_y_at = clock;
    const double vx = velocity_x(f.path, (double)s - 1.0) * per_second, vy = velocity_y(f.path, (double)s - 1.0) * per_second;
    if (hit & 1) grip((f.path.x((double)s) > f.path.w * 0.5 ? -vy : vy) / radius);
    if (hit & 2) grip((f.path.y((double)s) > f.path.h * 0.5 ? vx : -vx) / radius);
    if (hit == 3) {   // a corner: a burst of spin, a pop and a flash, and straight on out of it
      f.spin += (f.spin >= 0 ? 1.0 : -1.0) * kCornerSpin; f.pop_at = clock;
      if (now - flash_at >= 1.5) flash_at = now;
      new_launch(f, w, h, f.path.x((double)s), f.path.y((double)s));
      break;
    }
  }
  if (f.path.corner_step < 0 && f.t > 12000.0) new_launch(f, w, h, f.path.x(f.t), f.path.y(f.t));
  f.x = (float)f.path.x(f.t); f.y = (float)f.path.y(f.t);
  auto squash = [&](double at) { const double a = clock - at; return a >= 0 && a < 0.18 ? (float)(1.0 - a / 0.18) : 0.0f; };
  const float sx = squash(f.squash_x_at), sy = squash(f.squash_y_at);
  float pop = 1.0f;
  if (const double a = clock - f.pop_at; f.pop_at >= 0 && a >= 0 && a < 0.35) pop += 0.22f * (float)std::sin(3.14159265358979 * a / 0.35);
  f.scale_x = (1.0f - 0.22f * sx + 0.12f * sy) * pop; f.scale_y = (1.0f - 0.22f * sy + 0.12f * sx) * pop;
  f.spin = std::clamp(f.spin, -kMaxSpin, kMaxSpin) * std::exp(-dt / kSpinFade);
  f.turn = std::remainder(f.turn + f.spin * dt, 6.283185307179586);
}

// Let go of a pull: it flies off the other way, the faster the further it was pulled, spinning by where it was held.
void sling(Face& f, float gw, float gh, double now, float dir_x, float dir_y, float power, double spin_add) {
  const float w = gw - f.size, h = gh - f.size;
  Launch l = launch(w, h, step_length(gh - f.size), false, f.rng, std::clamp((double)f.x, 0.0, (double)w), std::clamp((double)f.y, 0.0, (double)h));
  const double len = std::max(1e-6, std::hypot((double)dir_x, (double)dir_y)), speed = step_length(gh - f.size);
  l.mirror_x = dir_x < 0; l.mirror_y = dir_y < 0;
  l.vx = std::max(0.05, speed * std::abs(dir_x) / len); l.vy = std::max(0.05, speed * std::abs(dir_y) / len);
  l.x0 = l.mirror_x ? w - std::clamp((double)f.x, 0.0, (double)w) : std::clamp((double)f.x, 0.0, (double)w);
  l.y0 = l.mirror_y ? h - std::clamp((double)f.y, 0.0, (double)h) : std::clamp((double)f.y, 0.0, (double)h);
  l.corner_step = -1;
  f.path = l; f.box_w = w; f.box_h = h; f.t = 0; f.last_step = 0;
  f.slung_at = now - f.held; f.slung_power = power;
  f.spin = std::clamp(f.spin + spin_add, -kMaxSpin, kMaxSpin);
}

int face_at(const std::vector<Face>& faces, QPointF p) {
  for (int i = (int)faces.size() - 1; i >= 0; --i) {
    const Face& f = faces[i]; const float c = f.size * 0.5f;
    if (std::hypot(p.x() - (f.x + c), p.y() - (f.y + c)) <= c) return i;
  }
  return -1;
}
}  // namespace

void EggOverlay::tick() {
  auto& S = *s_;
  const double now = now_s();
  const double dt = S.last > 0 ? std::clamp(now - S.last, 0.0, 0.1) : 1.0 / 60.0;
  S.last = now;
  // The code from the keyboard while the launcher is in front (arrows, then B A or A B).
  if (window_->isActiveWindow()) { if (const int code = S.keys.feed(S.key_bits)) send(code == kWalter ? 1 : 0); }
  else S.key_bits = 0;
  if (S.faces.empty()) { if (isVisible()) hide(); return; }
  if (window_->isMinimized()) return;
  const float gw = (float)window_->width(), gh = (float)window_->height();
  for (Face& f : S.faces) move_face(f, gw, gh, now, dt, S.flash_at);
  if (S.grabbed >= 0 && S.grabbed < (int)S.faces.size()) {   // a held face follows the pointer
    Face& f = S.faces[S.grabbed];
    f.x = std::clamp((float)S.drag_at.x() - f.grab_dx, 0.0f, gw - f.size);
    f.y = std::clamp((float)S.drag_at.y() - f.grab_dy, 0.0f, gh - f.size);
  }
  setGeometry(window_->rect());
  if (!isVisible()) { show(); raise(); }   // the controller's hand raises itself above it
  update();
}

void EggOverlay::paintEvent(QPaintEvent*) {
  auto& S = *s_;
  QPainter g(this);
  g.setRenderHint(QPainter::SmoothPixmapTransform);
  for (const Face& f : S.faces) {
    const int size = (int)f.size;
    if (size < 4) continue;
    S.size_pictures(f.which, size);
    g.save();
    g.translate(f.x + size * 0.5f, f.y + size * 0.5f);
    g.rotate(f.turn * 180.0 / 3.14159265358979);
    g.scale(f.scale_x, f.scale_y);
    const QImage& glow = S.glow_sized[f.which][f.bounces % 7];
    const float gs = (float)glow.width();
    g.drawImage(QRectF(-gs * 0.5f, -gs * 0.5f, gs, gs), glow);
    g.drawImage(QRectF(-size * 0.5f, -size * 0.5f, size, size), S.face_sized[f.which]);
    g.restore();
  }
  if (const double since = now_s() - S.flash_at; since >= 0 && since < 0.75)   // a corner's flash
    g.fillRect(rect(), QColor(255, 255, 255, int(110 * (1.0 - since / 0.75))));
}

bool EggOverlay::eventFilter(QObject* o, QEvent* e) {
  auto& S = *s_;
  const auto type = e->type();
  if ((type == QEvent::KeyPress || type == QEvent::KeyRelease) && window_->isActiveWindow()) {
    auto* k = static_cast<QKeyEvent*>(e);
    if (k->isAutoRepeat()) return false;
    uint16_t bit = 0;
    switch (k->key()) {
      case Qt::Key_Up: bit = kDU; break;
      case Qt::Key_Down: bit = kDD; break;
      case Qt::Key_Left: bit = kDL; break;
      case Qt::Key_Right: bit = kDR; break;
      case Qt::Key_A: bit = kA; break;
      case Qt::Key_B: bit = kB; break;
      case Qt::Key_Escape: if (type == QEvent::KeyPress && !S.faces.empty()) clear(); return false;
      default: return false;
    }
    if (type == QEvent::KeyPress) S.key_bits |= bit; else S.key_bits &= ~bit;
    return false;   // the keys still do what they do
  }
  if (S.faces.empty() || !o->isWidgetType()) return false;
  auto* w = static_cast<QWidget*>(o);
  if (w->window() != window_) return false;
  if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove && type != QEvent::MouseButtonRelease) return false;
  auto* m = static_cast<QMouseEvent*>(e);
  const QPointF p = mapFromGlobal(m->globalPosition());
  if (type == QEvent::MouseButtonPress && m->button() == Qt::LeftButton) {
    const int i = face_at(S.faces, p);
    if (i < 0) return false;
    Face& f = S.faces[i];
    f.grabbed = true; f.spin = 0; f.grab_dx = float(p.x() - f.x); f.grab_dy = float(p.y() - f.y);
    S.grabbed = i; S.grab_at = p; S.drag_at = p;
    return true;   // the face's, not the page's
  }
  if (S.grabbed < 0 || S.grabbed >= (int)S.faces.size()) return false;
  if (type == QEvent::MouseMove) { S.drag_at = p; return true; }
  if (type == QEvent::MouseButtonRelease && m->button() == Qt::LeftButton) {
    S.drag_at = p;
    Face& f = S.faces[S.grabbed];
    f.grabbed = false;
    const float gw = (float)window_->width(), gh = (float)window_->height();
    const float dx = float(S.grab_at.x() - S.drag_at.x()), dy = float(S.grab_at.y() - S.drag_at.y());   // pulled one way, it flies the other
    const float power = std::clamp((float)std::hypot(dx, dy) / std::max(1.0f, f.size * 2.0f), 0.0f, 1.0f);
    const double off = ((double)f.grab_dx - f.size * 0.5) / std::max(1.0, f.size * 0.5);   // held off-centre: it spins
    if (power > 0.02f) sling(f, gw, gh, now_s(), dx, dy, power, -off * kSlingSpin * power);
    else new_launch(f, gw - f.size, gh - f.size, std::clamp((double)f.x, 0.0, (double)(gw - f.size)), std::clamp((double)f.y, 0.0, (double)(gh - f.size)));
    S.grabbed = -1;
    return true;
  }
  return false;
}
