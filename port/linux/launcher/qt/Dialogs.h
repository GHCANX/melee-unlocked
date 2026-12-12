// The launcher's dialogs: What's new, Choose version and Send logs, plus the one-time prompts (update available,
// the crash report offer). Stock widgets on the application palette (Theme::apply_app_style).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QString>
#include <string>

class QWidget;

namespace dialogs {
void whats_new(QWidget* parent);
void send_logs(QWidget* parent);
// The Windows launcher's popup menus, opened at the mouse.
void choose_version_menu(QWidget* parent);
bool slippi_menu(QWidget* parent);    // true: open the Game page (a pick, or Show my account)
void yougame_menu(QWidget* parent);   // signed in: Open YouGame, Disconnect (switch account)
void yougame_connect(QWidget* parent);   // Connect, or Disconnect after a Yes
// Browse... and a dropped file: an RVZ/WIA image unpacks, a disc that is not Melee 1.02 is refused with Windows' words.
void browse(QWidget* parent);
void use_disc(QWidget* parent, const QString& file);
// The Beta lobby's Create room (launcher_skin_beta.inl beta_create_dialog): Privacy, Room size, Password, Mode, Stocks
// and Items; Create room starts the game into the room with them.
void create_room(QWidget* parent);
// The room password box (Windows launcher_yglobby.cpp ask_room_password, 1.0.72): "This room needs a password.", a
// masked line of up to 24 characters, Join and Cancel. False: Cancel. Join stays off while the line is empty.
bool room_password(QWidget* parent, std::string* out);
// Your mains (the Windows mains grid): the 26 character icons; a click adds one as your picture, a click on a picked
// one takes it off, up to three. Saved on every click.
void pick_mains(QWidget* parent);
// Called every tick: opens the update prompt, the crash offer or What's new once each, when core asks.
void prompts(QWidget* parent);
}  // namespace dialogs
