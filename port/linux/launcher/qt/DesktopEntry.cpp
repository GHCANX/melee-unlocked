// SPDX-License-Identifier: GPL-2.0-or-later
#include "DesktopEntry.h"
#include "Theme.h"
#include "launcher_core.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <cstdlib>

using theme::L10;

namespace desktop_entry {
namespace {
QString data_home() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation); }   // ~/.local/share
QString entry_path() { return data_home() + QStringLiteral("/applications/MeleeUnlocked.desktop"); }
QString icon_path() { return data_home() + QStringLiteral("/icons/hicolor/256x256/apps/meleeunlocked.png"); }

// An Exec= argument, quoted as the Desktop Entry spec says, then escaped as a desktop file string.
QString exec_quote(const QString& path) {
  QString q;
  for (const QChar c : path) {
    if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$') || c == QLatin1Char('\\')) q += QLatin1Char('\\');
    if (c == QLatin1Char('%')) q += QLatin1Char('%');
    q += c;
  }
  q = QLatin1Char('"') + q + QLatin1Char('"');
  return q.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
}

QByteArray entry_text() {
  const QString exe = QCoreApplication::applicationFilePath();
  const QString text = QStringLiteral(
      "[Desktop Entry]\n"
      "Type=Application\n"
      "Name=Melee Unlocked\n"
      "Comment=Super Smash Bros. Melee, natively\n"
      "Exec=%1 %u\n"
      "Path=%2\n"
      "Icon=meleeunlocked\n"
      "Terminal=false\n"
      "Categories=Game;\n"
      "MimeType=x-scheme-handler/meleeunlocked;\n"
      "StartupWMClass=MeleeUnlocked\n")
      .arg(exec_quote(exe), QFileInfo(exe).absolutePath());
  return text.toUtf8();
}

bool write_if_changed(const QString& path, const QByteArray& bytes, bool* changed) {
  QFile old(path);
  if (old.open(QIODevice::ReadOnly) && old.readAll() == bytes) return true;
  QDir().mkpath(QFileInfo(path).absolutePath());
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) return false;
  *changed = true;
  return true;
}

bool test_run() { return std::getenv("MELEE_LAUNCHER_TEST") || std::getenv("MELEE_LAUNCHER_TEST_NO_API"); }
}  // namespace

bool install() {
  bool changed = false;
  QByteArray png;
  {
    const QPixmap icon = QIcon(QStringLiteral(":/icons/melee-unlocked.ico")).pixmap(256, 256);
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    icon.save(&buf, "PNG");
  }
  bool icon_changed = false;
  if (!png.isEmpty() && !write_if_changed(icon_path(), png, &icon_changed)) return false;
  if (!write_if_changed(entry_path(), entry_text(), &changed)) return false;
  if (changed) {   // the menu's cache and the link handler; both tools are optional and only read our home folder
    const QString apps = data_home() + QStringLiteral("/applications");
    QProcess::startDetached(QStringLiteral("update-desktop-database"), {apps});
    QProcess::startDetached(QStringLiteral("xdg-mime"), {QStringLiteral("default"), QStringLiteral("MeleeUnlocked.desktop"),
                                                          QStringLiteral("x-scheme-handler/meleeunlocked")});
  }
  return true;
}

void refresh() {
  if (test_run() || core::settings::ini_value("desktopoffer") != "1") return;
  if (QFile::exists(entry_path())) install();
}

bool offer_due() { return !test_run() && core::settings::ini_value("desktopoffer").empty(); }

void offer(QWidget* parent) {
  QMessageBox box(QMessageBox::Question, L10(QStringLiteral("Melee Unlocked")),
                  L10(QStringLiteral("Add Melee Unlocked to your applications menu?")), QMessageBox::Yes | QMessageBox::No, parent);
  box.setInformativeText(L10(QStringLiteral("Links from yougame.co then open this launcher too. Nothing is written outside your home folder.")));
  box.setDefaultButton(QMessageBox::Yes);
  const bool yes = box.exec() == QMessageBox::Yes;
  core::settings::set_ini_value("desktopoffer", "1");
  if (yes && !install())
    QMessageBox::warning(parent, L10(QStringLiteral("Melee Unlocked")),
                         L10(QStringLiteral("The applications menu entry could not be written to %1.")).arg(entry_path()));
}

}  // namespace desktop_entry
