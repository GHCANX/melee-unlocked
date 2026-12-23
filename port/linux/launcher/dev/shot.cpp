// Opens the Qt launcher window on the current platform and saves its own render (QWidget::grab) of several pages.
//   shot_test <launcher folder> <output prefix> [disc] [width height]
// GNOME on Wayland blocks screenshots of other windows, so this renders the window itself.
#include "DesktopEntry.h"
#include "EggOverlay.h"
#include "PadInput.h"
#include "MainWindow.h"
#include "SkinCanvas.h"
#include "Theme.h"
#include "pages/ReplaysPage.h"
#include "pages/ModsPage.h"
#include "launcher_core.h"
#include <QApplication>
#include <QDialog>
#include <QLineEdit>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "shot_test <launcher folder> <output prefix> [disc] [width height]\n"); return 2; }
  // Never the real YouGame: a closed local port unless a stand-in is given (the lobby's counts load signed out).
  if (!std::getenv("MELEE_YOUGAME_SITE")) { setenv("MELEE_LAUNCHER_TEST", "1", 1); setenv("MELEE_YOUGAME_SITE", "http://127.0.0.1:9", 1); }
  else setenv("MELEE_LAUNCHER_TEST", "1", 1);
  QApplication app(argc, argv);
  theme::load_fonts();
  QApplication::setFont(theme::font(theme::Face::F13));
  core::init(1, argv);
  core::settings::set_dir(argv[1]);
  core::settings::load_ini();
  if (argc > 3 && *argv[3]) core::settings::set_iso(argv[3]);
  MainWindow w;
  if (argc > 5) w.resize(std::atoi(argv[4]), std::atoi(argv[5]));
  w.show();
  const QString base = QString::fromLocal8Bit(argv[2]);
  struct Step { int nav; const char* name; };
  static const Step steps[] = {{0, "play"}, {2, "game"}, {5, "build"}, {3, "replays"}, {3, "stats"}, {4, "mods"}, {1, "spectate"}};
  std::function<void(int)> run = [&](int i) {
    if (i == 7 && std::getenv("SHOT_COLOR")) {   // the palette tool: Launcher color, a drag on the wheel, then Esc or Apply
      static int round = 0;
      auto* c = w.findChild<SkinCanvas*>();
      auto s = c->state(); s.nav = 0; c->set_state(s);
      QTimer::singleShot(1000, [&] {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu) std::printf("no menu\n");
        if (menu) {
          menu->grab().save(base + "-look-menu.png");
          for (QAction* a : menu->actions())
            if (a->text() == theme::L10(QStringLiteral("Launcher color"))) {
              menu->setActiveAction(a);
              QKeyEvent k(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
              QApplication::sendEvent(menu, &k);
            }
        }
        QTimer::singleShot(1200, [&] {
          auto* d = qobject_cast<QDialog*>(QApplication::activePopupWidget());
          if (!d) { std::printf("no picker\n"); app.quit(); return; }
          auto mouse = [&](QEvent::Type t, QPointF p) {
            QMouseEvent e(t, p, d->mapToGlobal(p), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(d, &e);
          };
          // A drag across the wheel to a red near its right edge.
          mouse(QEvent::MouseButtonPress, {160, 170}); mouse(QEvent::MouseMove, {180, 175}); mouse(QEvent::MouseMove, {205, 170});
          mouse(QEvent::MouseButtonRelease, {205, 170});
          QTimer::singleShot(300, [&, d] {
            d->grab().save(base + "-color-picker.png");
            w.grab().save(base + (round == 0 ? "-color-preview.png" : "-color-applied-preview.png"));
            std::printf("hex=%s\n", qPrintable(d->findChild<QLineEdit*>()->text()));
            if (round++ == 0) {
              d->reject();   // Esc: the old colour comes back and nothing is saved
              QTimer::singleShot(300, [&] { w.grab().save(base + "-color-escaped.png"); run(7); });
            } else {
              auto* hex = d->findChild<QLineEdit*>(); hex->setText(QStringLiteral("#E07A2E")); emit hex->returnPressed();
              QTimer::singleShot(300, [&] { w.grab().save(base + "-color-applied.png"); unsetenv("SHOT_COLOR"); run(7); });
            }
          });
        });
      });
      c->trigger(skin::A_TOOL, 1);
      return;
    }
    if (i == 7 && std::getenv("SHOT_PAD")) {   // a controller, simulated: the code, then the hand onto Spectate and A
      unsetenv("SHOT_PAD");
      auto* c = w.findChild<SkinCanvas*>();
      auto s = c->state(); s.nav = 0; c->set_state(s);
      auto* pad = w.findChild<PadInput*>();
      auto* egg = w.findChild<EggOverlay*>();
      if (!pad || !egg) { std::printf("no pad or egg\n"); app.quit(); return; }
      // Each button pressed for 3 polls then released for 3, as a person taps it.
      const uint16_t U = 8, D = 4, L = 1, R = 2, A = 0x100, B = 0x200;
      for (uint16_t b : {U, U, D, D, L, R, L, R, A, B}) {
        for (int k = 0; k < 3; ++k) pad->feed(true, b, 0, 0, 0, 0);
        for (int k = 0; k < 3; ++k) pad->feed(true, 0, 0, 0, 0, 0);
      }
      std::printf("faces after the pad code (A B, Walter): %d\n", egg->faces());
      std::printf("popup=%s modal=%s active=%s\n", QApplication::activePopupWidget() ? QApplication::activePopupWidget()->metaObject()->className() : "-",
                  QApplication::activeModalWidget() ? QApplication::activeModalWidget()->metaObject()->className() : "-",
                  QApplication::activeWindow() ? QApplication::activeWindow()->metaObject()->className() : "-");
      // The keyboard: arrows then B A (Bailey), each key down for a few of the egg's ticks.
      auto press_keys = std::make_shared<std::vector<int>>(std::vector<int>{Qt::Key_Up, Qt::Key_Up, Qt::Key_Down, Qt::Key_Down, Qt::Key_Left,
                                                                             Qt::Key_Right, Qt::Key_Left, Qt::Key_Right, Qt::Key_B, Qt::Key_A});
      w.activateWindow();
      QApplication::setActiveWindow(&w);   // the harness window never gets focus from the desktop: mark it active
      auto next = std::make_shared<std::function<void(size_t)>>();
      *next = [&, press_keys, next, pad, egg, c](size_t k) {
        if (k == press_keys->size()) {
          std::printf("faces after the keyboard code (B A, Bailey): %d (window active: %d)\n", egg->faces(), int(w.isActiveWindow()));
          // The hand: from (240,120) left onto Spectate, then A.
          for (int p = 0; p < 9; ++p) pad->feed(true, 0, -1, 0, 0, 0);
          std::printf("hand at %.0f,%.0f nav=%d\n", pad->hand().x(), pad->hand().y(), c->state().nav);
          QTimer::singleShot(100, [&, pad, c] {
            w.grab().save(base + "-pad-hand.png");
            pad->feed(true, 0x100, 0, 0, 0, 0); pad->feed(true, 0, 0, 0, 0, 0);
            std::printf("after A: nav=%d\n", c->state().nav);
            QTimer::singleShot(1200, [&] { w.grab().save(base + "-pad-egg.png"); run(7); });
          });
          return;
        }
        QKeyEvent d(QEvent::KeyPress, (*press_keys)[k], Qt::NoModifier);
        QApplication::sendEvent(&w, &d);
        QTimer::singleShot(60, [&, press_keys, next, k] {
          QKeyEvent u(QEvent::KeyRelease, (*press_keys)[k], Qt::NoModifier);
          QApplication::sendEvent(&w, &u);
          QTimer::singleShot(60, [next, k] { (*next)(k + 1); });
        });
      };
      (*next)(0);
      return;
    }
    if (i == 7 && std::getenv("SHOT_RAIL")) {   // a click on the rail picture, then Bring back Bailey
      unsetenv("SHOT_RAIL");
      QTimer::singleShot(800, [&] {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu) { std::printf("no menu\n"); return; }
        menu->grab().save(base + "-rail-menu.png");
        for (QAction* a : menu->actions())
          if (a->text() == theme::L10(QStringLiteral("Bring back Bailey"))) {
            menu->setActiveAction(a);
            QKeyEvent k(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(menu, &k);
          }
      });
      auto* c = w.findChild<SkinCanvas*>();
      auto s = c->state(); s.nav = 0; c->set_state(s);
      c->trigger(skin::A_RAIL_ART, 0);
      QTimer::singleShot(300, [&] { w.grab().save(base + "-rail-bailey-back.png"); run(7); });
      return;
    }
    if (i == 7 && std::getenv("SHOT_DESKTOP")) {   // the first start's applications menu question, answered Yes
      unsetenv("SHOT_DESKTOP");
      QTimer::singleShot(800, [&] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) { std::printf("no question\n"); return; }
        box->grab().save(base + "-desktop-offer.png");
        box->button(QMessageBox::Yes)->click();
      });
      desktop_entry::offer(&w);
      std::printf("desktopoffer=%s\n", core::settings::ini_value("desktopoffer").c_str());
      run(7);
      return;
    }
    if (i == 7) { std::printf("platform=%s\n", qPrintable(QGuiApplication::platformName())); app.quit(); return; }
    auto* c = w.findChild<SkinCanvas*>();
    auto s = c->state(); s.nav = steps[i].nav; c->set_state(s);
    auto* replays = w.findChild<pages::ReplaysPage*>();
    if (i == 3) replays->shown();
    if (i == 5) w.findChild<pages::ModsPage*>()->shown();
    if (i == 4) { auto* list = w.findChild<pages::ReplayList*>(); if (list->on_stats && !list->rows().empty()) list->on_stats(0); }
    QTimer::singleShot(i >= 3 ? 3000 : 500, [&, i] { if (i == 3 || i == 4) w.findChild<pages::ReplaysPage*>()->refresh();
      if (i == 5) w.findChild<pages::ModsPage*>()->refresh(); w.grab().save(base + "-" + steps[i].name + ".png");
      if (i == 4) {   // the Kills and Openings tables further down
        auto* st = w.findChild<pages::StatsPanel*>();
        st->verticalScrollBar()->setValue(st->verticalScrollBar()->maximum() / 2);
        w.grab().save(base + "-stats-tables.png");
        // The Highlights view, once its games are read.
        if (st->on_back) st->on_back();
        auto* page = w.findChild<pages::ReplaysPage*>();
        page->set_view(true);
        QTimer::singleShot(3000, [&, page] {
          page->refresh();
          w.grab().save(base + "-highlights.png");
          page->set_view(false);
          run(5);
        });
        return;
      } run(i + 1); });
  };
  QTimer::singleShot(1500, [&] { run(0); });
  const int r = app.exec();
  core::shutdown();
  return r;
}
