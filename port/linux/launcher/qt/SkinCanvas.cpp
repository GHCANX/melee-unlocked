// SPDX-License-Identifier: GPL-2.0-or-later
#include "SkinCanvas.h"
#include "LobbyPaint.h"
#include "ChatText.h"
#include "MeleeText.h"
#include "Theme.h"
#include "launcher_core.h"

#include <QFile>
#include <QImageReader>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QStackedWidget>
#include <QWheelEvent>

#include <algorithm>
#include <cstring>

using theme::L10;
using theme::L10a;

namespace {
// Bailey: port/app/bailey_cut.bmp, 32 bpp premultiplied BGRA, top-down (as the Windows launcher loads her).
QImage load_premultiplied_bmp(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return {};
  const QByteArray b = f.readAll();
  auto u32 = [&](int o) { return o + 4 <= b.size() ? uint32_t(uint8_t(b[o])) | uint32_t(uint8_t(b[o + 1])) << 8 | uint32_t(uint8_t(b[o + 2])) << 16 | uint32_t(uint8_t(b[o + 3])) << 24 : 0u; };
  const uint32_t data = u32(10);
  const int w = int32_t(u32(18)), h = int32_t(u32(22));
  const int bpp = b.size() > 29 ? uint8_t(b[28]) | uint8_t(b[29]) << 8 : 0, rows = h < 0 ? -h : h;
  if (bpp != 32 || w <= 0 || rows <= 0 || w > 4096 || rows > 4096 || data + size_t(w) * rows * 4 > size_t(b.size())) return {};
  QImage im(w, rows, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < rows; ++y)
    std::memcpy(im.scanLine(y), b.constData() + data + size_t(h < 0 ? y : rows - 1 - y) * w * 4, size_t(w) * 4);
  return im;
}
}  // namespace

QString SkinCanvas::rail_image_path() {
  const QString dir = QString::fromStdString(core::settings::dir());
  for (const char* ext : {".png", ".jpg", ".jpeg", ".bmp", ".gif"}) {
    const QString f = dir + QStringLiteral("/rail-image") + QLatin1String(ext);
    if (QFile::exists(f)) return f;
  }
  return {};
}

// Windows load_rail_art: the player's picture at up to 360 by 600 (the roomiest place it is shown, twice over for
// sharp screens), else Bailey. Drawn at half that, never larger than it loaded.
void SkinCanvas::reload_art() {
  art_ = QImage();
  if (const QString custom = rail_image_path(); !custom.isEmpty()) {
    QImageReader r(custom);
    r.setAutoTransform(true);
    QImage im = r.read();
    if (!im.isNull()) {
      if (im.width() > 360 || im.height() > 600) im = im.scaled(360, 600, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      im = im.convertToFormat(QImage::Format_ARGB32_Premultiplied);
      im.setDevicePixelRatio(2.0);
      art_ = im;
    }
  }
  if (art_.isNull()) art_ = load_premultiplied_bmp(QStringLiteral(":/art/bailey_cut.bmp"));
  update();
}

SkinCanvas::SkinCanvas(QWidget* parent) : QWidget(parent) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);   // Up and Down move between the sidebar's pages
  setAccessibleName(L10(QStringLiteral("Melee Unlocked")));
  setAttribute(Qt::WA_OpaquePaintEvent);
  reload_art();
  pages_ = new QStackedWidget(this);
  pages_->setAttribute(Qt::WA_TranslucentBackground);
  search_ = new QLineEdit(this);
  search_->setPlaceholderText(L10(QStringLiteral("Search players")));
  search_->setMaxLength(30);
  search_->setFrame(false);
  search_->setAccessibleName(L10(QStringLiteral("Search players")));
  search_->setFocusPolicy(Qt::ClickFocus);   // typing elsewhere never lands in it
  connect(search_, &QLineEdit::textChanged, this, [this](const QString& t) { state_.search = t; state_.rail_skip = 0; update(); });
  code_ = new QLineEdit(this);
  code_->setPlaceholderText(L10(QStringLiteral("Friends room code or username")));
  code_->setMaxLength(64);
  code_->setFrame(false);
  code_->setAccessibleName(L10(QStringLiteral("Friends room code or username")));
  code_->setFocusPolicy(Qt::ClickFocus);
  connect(code_, &QLineEdit::returnPressed, this, [this] { if (on_act_) on_act_(skin::A_JOIN_CODE, 0); });
  chat_ = new QLineEdit(this);
  chat_->setPlaceholderText(L10(QStringLiteral("Message everyone")));
  chat_->setMaxLength(300);
  chat_->setFrame(false);
  chat_->setAccessibleName(L10(QStringLiteral("Chat")));
  chat_->setFocusPolicy(Qt::ClickFocus);
  chat_->hide();
  connect(chat_, &QLineEdit::returnPressed, this, [this] {
    const QString t = chat_->text().trimmed();
    if (t.isEmpty()) return;
    if (on_chat_) on_chat_(t);
    chat_->clear();
  });
  place_children();
}

void SkinCanvas::set_state(const skin::State& state) {
  const bool layout = state.nav != state_.nav || state.party_card() != state_.party_card() || state.beta != state_.beta;
  const QString search = state_.search;
  const int rail_skip = state_.rail_skip, list_skip = layout ? 0 : state_.list_skip;
  const double chat_scroll = state_.chat_scroll;
  state_ = state;
  state_.search = search;   // the boxes and the wheel belong to the canvas
  state_.rail_skip = rail_skip;
  state_.list_skip = list_skip;
  state_.chat_scroll = chat_scroll;
  if (compact()) pages_->setCurrentIndex(state_.nav - 2);
  if (layout) place_children();
  update();
}

double SkinCanvas::scale() const {
  if (compact()) return 1.0;
  return std::min({1.0, width() / 1264.0, height() / 560.0});
}

void SkinCanvas::place_children() {
  const double f = scale();
  const auto& P = theme::pal();
  if (compact()) {
    pages_->setGeometry(int(skin::kCompactSidebar), 0, width() - int(skin::kCompactSidebar), height());
    pages_->show();
    search_->hide();
    code_->hide();
    chat_->hide();
  } else {
    pages_->hide();
    const double x0 = width() / f - skin::kRail + 13;
    search_->setGeometry(QRect(QPoint(int((x0 + 38) * f), int(66 * f)), QPoint(int((x0 + 236) * f), int(86 * f))));
    search_->setFont(theme::font_px(13 * f, QFont::Normal));
    search_->setStyleSheet(QStringLiteral("QLineEdit { background: %1; color: %2; border: none; }")
                               .arg(P.page.name(), P.text.name()));
    search_->setVisible(!state_.party_card());   // the Beta's party card stands there
    const QString cue = state_.beta ? L10(QStringLiteral("Name, code or invite link")) : L10(QStringLiteral("Friends room code or username"));
    if (code_->placeholderText() != cue) { code_->setPlaceholderText(cue); code_->setAccessibleName(cue); }
    if (state_.nav == 0 && !chat_box_.isEmpty()) {
      chat_->setGeometry(QRect(QPoint(int(chat_box_.left() * f), int(chat_box_.top() * f)), QPoint(int(chat_box_.right() * f), int(chat_box_.bottom() * f))));
      chat_->setFont(theme::font_px(13 * f, QFont::Normal));
      chat_->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; color: %1; border: none; }").arg(P.text.name()));
      chat_->show();
    } else {
      chat_->hide();
    }
    if (state_.nav == 0 && !code_box_.isEmpty()) {   // the Play page's room code box
      code_->setGeometry(QRect(QPoint(int(code_box_.left() * f), int(code_box_.top() * f)), QPoint(int(code_box_.right() * f), int(code_box_.bottom() * f))));
      code_->setFont(theme::font_px(13 * f, QFont::Normal));
      code_->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; color: %1; border: none; }").arg(P.text.name()));
      code_->show();
    } else {
      code_->hide();
    }
  }
}

void SkinCanvas::resizeEvent(QResizeEvent*) { place_children(); }

void SkinCanvas::paintEvent(QPaintEvent*) {
  QPainter p(this);
  const auto& P = theme::pal();
  const double f = scale();
  p.scale(f, f);
  skin::Paint c{p, width() / f, height() / f, hot_act_, hot_arg_, {}};
  c.R = skin::page_right(c.W);
  const double sw = compact() ? skin::kCompactSidebar : skin::kSidebar;
  // The page: a gradient from page_top down to page over 320 px, then the grain.
  const QRectF page(sw, 0, c.W - sw - (compact() ? 0 : skin::kRail), c.H);
  QLinearGradient g(0, 0, 0, std::min(c.H, 320.0));
  g.setColorAt(0, P.page_top);
  g.setColorAt(1, P.page);
  p.fillRect(page, g);
  p.save();
  p.setClipRect(page);
  p.setBrushOrigin(page.topLeft());
  p.fillRect(page, QBrush(theme::grain_tile()));
  p.restore();

  skin::paint_sidebar(c, state_, sw, compact(), art_);
  if (!compact()) {
    const double bottom = c.H;
    const auto f13 = theme::font(theme::Face::F13);
    QRectF code_box, chat_box;
    if (state_.nav == 0) {
      melee_text::draw(p, L10(QStringLiteral("Play")), 244, 24.1, 46, Qt::white, 0, 12);
      const double w = std::max(190.0, melee_text::width(L10(QStringLiteral("Play Melee")), 26) + 48);
      skin::frame_button(c, c.R - w, 20, w, 44, L10(QStringLiteral("Play Melee")), 26, skin::A_PLAY_OFFLINE, 0, state_.busy);
      skin::paint_play_lobby(c, state_, bottom, &code_box, &chat_box);
    } else {
      melee_text::draw(p, L10(QStringLiteral("Spectate")), 244, 24.1, 46, Qt::white, 0, 12);
      skin::paint_spectate(c, state_, bottom);
    }
    if (code_box != code_box_ || chat_box != chat_box_) { code_box_ = code_box; chat_box_ = chat_box; place_children(); }
    skin::paint_status_line(c, state_, bottom);
    skin::paint_rail(c, state_);
    skin::paint_toast(c, state_.toast);
  }
  hits_ = c.hits;
  chat_area_ = c.chat_area;
  pick_button_ = c.pick_button;
  chat_scroll_max_ = c.chat_scroll_max;
  if (state_.chat_scroll > chat_scroll_max_) { state_.chat_scroll = chat_scroll_max_; update(); }
}

const skin::Hit* SkinCanvas::hit_at(const QPointF& pos) const {
  const QPointF m = pos / scale();
  for (int i = hits_.size() - 1; i >= 0; --i)   // the last one laid down is on top
    if (hits_[i].r.contains(m)) return &hits_[i];
  return nullptr;
}

void SkinCanvas::mouseMoveEvent(QMouseEvent* e) {
  const skin::Hit* h = hit_at(e->position());
  const int act = h ? h->act : -1, arg = h ? h->arg : 0;
  setCursor(h ? Qt::PointingHandCursor : Qt::ArrowCursor);
  if (act != hot_act_ || arg != hot_arg_) { hot_act_ = act; hot_arg_ = arg; update(); }
}
void SkinCanvas::leaveEvent(QEvent*) {
  if (hot_act_ != -1) { hot_act_ = -1; update(); }
}
void SkinCanvas::mousePressEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return;
  if (const skin::Hit* h = hit_at(e->position())) {
    const int act = h->act, arg = h->arg;
    if (act == skin::A_CHAT_NEWEST) { state_.chat_scroll = 0; update(); return; }   // the chat's own: back to the latest
    if (act == skin::A_PICK) { open_picker(); return; }
    if (on_act_) on_act_(act, arg);
  }
}

void SkinCanvas::wheelEvent(QWheelEvent* e) {
  if (compact()) return;
  const QPointF m = e->position() / scale();
  if (chat_area_.contains(m)) {   // the public chat: 48 units a notch, never past the oldest line or below the newest
    const double before = state_.chat_scroll;
    state_.chat_scroll = std::clamp(state_.chat_scroll + e->angleDelta().y() * 48.0 / 120, 0.0, std::max(0.0, chat_scroll_max_));
    if (state_.chat_scroll != before) update();
    return;
  }
  const int rows = -e->angleDelta().y() / 40;   // three rows a notch
  if (!rows) return;
  if (m.x() >= width() / scale() - skin::kRail) state_.rail_skip = std::max(0, state_.rail_skip + rows);
  else state_.list_skip = std::max(0, state_.list_skip + rows);
  update();
}
double SkinCanvas::page_right_px() const { return skin::page_right(width() / scale()) * scale(); }

// The public chat's emoji button: the picker above it, its picks typed into the chat box.
void SkinCanvas::open_picker() {
  const double f = scale();
  const QPoint anchor = mapToGlobal(QPoint(int(pick_button_.right() * f), int(pick_button_.top() * f)));
  QPointer<QLineEdit> box(chat_);
  chat_text::open_picker(this, anchor, [box](const QString& add) { if (box) box->insert(add); });
}

QString SkinCanvas::take_code() {
  const QString t = code_->text().trimmed();
  return t;
}

void SkinCanvas::keyPressEvent(QKeyEvent* e) {
  const int step = e->key() == Qt::Key_Up ? -1 : e->key() == Qt::Key_Down ? 1 : 0;
  if (step && on_act_) {
    const int next = state_.nav + step;
    if (next >= 0 && next <= 5) on_act_(skin::A_NAV, next);
    return;
  }
  QWidget::keyPressEvent(e);
}
