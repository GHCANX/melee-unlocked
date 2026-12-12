// SPDX-License-Identifier: GPL-2.0-or-later
// The applications menu entry and meleeunlocked:// links (Windows register_link_scheme, which writes HKCU at every
// start). On the first start the launcher offers "Add Melee Unlocked to your applications menu" once; on yes it
// writes ~/.local/share/applications/MeleeUnlocked.desktop and the icon, and makes it the handler for
// meleeunlocked:// links. After that every start rewrites the entry, so it follows a moved folder. Nothing is
// written outside the home folder.
#pragma once

class QWidget;

namespace desktop_entry {
// At every start: when the entry was added, write it again (the folder may have moved).
void refresh();
// The one-time question is due (no desktopoffer= line yet, and not a test run). dialogs::prompts asks it last,
// so it never opens over the update or crash prompts.
bool offer_due();
void offer(QWidget* parent);   // asks, saves desktopoffer=1 whatever the answer, installs on yes
// Writes the entry and the icon and registers the link type. false when a file could not be written.
bool install();
}  // namespace desktop_entry
