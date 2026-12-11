// The Online/Friends rail (launcher_skin.cpp rail()): the tabs with their counts, the Elo switch and the list
// (LobbyPaint.cpp). The search box is a QLineEdit the window places at the rail.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "LobbyPaint.h"
#include "SkinPaint.h"
#include "Theme.h"

#include <QPainter>

namespace skin {
using namespace theme;

void paint_rail(Paint& c, const State& s) {
  QPainter& p = c.p;
  const auto& P = pal();
  const double L0 = c.W - kRail, x0 = L0 + 13;
  p.fillRect(QRectF(L0, 0, c.W - L0, c.H), P.shell);
  p.fillRect(QRectF(L0, 0, 1, c.H), P.soft_shell);

  int friends = 0;
  for (const auto& q : s.lobby.players) friends += q.friend_;
  const QString tabs[2] = {L10(QStringLiteral("Online")) + (s.lobby.known ? QStringLiteral(" %1").arg(s.lobby.online) : QString()),
                           L10(QStringLiteral("Friends")) + (s.lobby.known ? QStringLiteral(" %1").arg(friends) : QString())};
  double x = x0 + 6;
  const QFont f13 = font(Face::F13);
  for (int i = 0; i < 2; ++i) {
    const double w = text_width(f13, tabs[i]);
    tx(p, tabs[i], x, 16, f13, s.rail_tab == i ? QColor(Qt::white) : P.dim);
    if (s.rail_tab == i) { hline(p, x, 37, w, P.accent); hline(p, x, 38, w, P.accent); }
    c.hit(QRectF(x - 4, 12, w + 8, 30), A_RAIL_TAB, i);
    x += w + 18;
  }
  // The Elo switch.
  const double sx = x0 + 247 - 6 - 28;
  fill_box(p, sx, 19.5, 28, 16, 8, s.elo ? P.accent : P.raised);
  dot(p, sx + (s.elo ? 14 : 2) + 6, 27.5, 12, Qt::white);
  const QFont f11 = font(Face::F11);
  const double ew = text_width(f11, QStringLiteral("Elo"));
  tx(p, QStringLiteral("Elo"), sx - 6 - ew, 20, f11, s.elo ? QColor(Qt::white) : P.dim);
  c.hit(QRectF(sx - 12 - ew, 14, ew + 40, 28), A_ELO);
  hline(p, x0, 49, 247, P.soft_shell);
  // The Beta lobby: your party in place of the search (launcher_skin.cpp rail(), PF2).
  if (s.party_card()) { paint_rail_list(c, s, x0, paint_party(c, s, x0, 57)); return; }
  // The search field's box; the QLineEdit sits inside it.
  fill_box(p, x0 + 4, 60, 239, 32, 7, P.page);
  icon(p, I_SEARCH, x0 + 14, 68, 16, P.dim);

  paint_rail_list(c, s, x0, 98);
}

}  // namespace skin
