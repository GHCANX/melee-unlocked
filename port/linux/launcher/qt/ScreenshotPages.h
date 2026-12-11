// SPDX-License-Identifier: GPL-2.0-or-later
// The offscreen smoke test (linux-launcher-qt/10-testing-and-cutover.md): MeleeUnlocked --screenshot-pages <dir>,
// only when MELEE_LAUNCHER_TEST=1. Opens each page, waits for its worker threads, saves QWidget renders at scale 1
// and 2, writes summary.json (what each page showed, the YouGame state, the lobby's counts) and exits: 0 when every
// page drew something. MELEE_LAUNCHER_TEST_SIGNIN=1 signs in by code first (against the YouGame stand-in).
#pragma once
#include <QString>

class QWidget;

namespace screenshot_pages {
QString requested(int argc, char** argv);   // the folder, or empty (also empty without MELEE_LAUNCHER_TEST=1)
void start(QWidget* window, const QString& dir);   // runs on the event loop; quits the app with its result
}  // namespace screenshot_pages
