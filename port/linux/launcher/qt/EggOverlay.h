// SPDX-License-Identifier: GPL-2.0-or-later
// The easter egg over the launcher (Windows launcher_egg.cpp): Up Up Down Down Left Right Left Right, then B A for
// Bailey or A B for Walter, on the keyboard or a controller. Faces bounce around the window with the character
// select's own paths, spin, squash and outline colours (runtime/gx/walter_egg.h); a face can be grabbed, pulled and
// let go to sling it; Esc clears them. Clicks that miss every face reach the launcher.
#pragma once
#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>

#include <cstdint>
#include <memory>
#include <vector>

class EggOverlay : public QWidget {
  Q_OBJECT
 public:
  explicit EggOverlay(QWidget* window);
  ~EggOverlay() override;
  void feed_pad(uint16_t buttons);   // a controller's buttons each poll (GameCube bits)
  void send(int which);              // 0 Bailey, 1 Walter
  void clear();
  int faces() const;

 protected:
  bool eventFilter(QObject* o, QEvent* e) override;
  void paintEvent(QPaintEvent*) override;

 private:
  struct State;
  void tick();
  std::unique_ptr<State> s_;
  QWidget* window_;
  QTimer timer_;
};
