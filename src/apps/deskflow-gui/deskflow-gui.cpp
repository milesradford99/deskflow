/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2024 Chris Rizzitello <sithord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2024 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/Constants.h"
#include "common/ExitCodes.h"
#include "common/I18N.h"
#include "common/PlatformInfo.h"
#include "common/UrlConstants.h"
#include "common/VersionInfo.h"
#include "gui/Diagnostic.h"
#include "gui/MainWindow.h"
#include "gui/Messages.h"
#include "gui/StyleUtils.h"
#include "gui/Theme.h"
#include "gui/clipboard/ClipboardHistory.h"
#include "gui/screenshot/ScreenshotTool.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDesktopServices>
#include <QLocalSocket>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSharedMemory>
#include <QThread>
#include <QTimer>
#include <QUrl>

#if defined(Q_OS_MACOS)
#include <Carbon/Carbon.h>
#include <cstdlib>
#endif

#if defined(Q_OS_UNIX) && defined(QT_DEBUG)
#include <QLoggingCategory>
#endif

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
#include "platform/XDGPortalRegistry.h"
#endif

using namespace deskflow::gui;

const static auto kHeader = QStringLiteral("%1: %2\n").arg(kAppName, kDisplayVersion);

int main(int argc, char *argv[])
{
#if defined(Q_OS_UNIX) && defined(QT_DEBUG)
  // Fixes Fedora bug where qDebug() messages aren't printed.
  QLoggingCategory::setFilterRules(QStringLiteral("*.debug=true\nqt.*=false"));
#endif

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
  if (QT_VERSION < QT_VERSION_CHECK(6, 10, 0))
    deskflow::platform::setAppId();
#endif

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
  // On Wayland an app can neither place its windows, keep them on top nor see the clipboard while
  // it is in the background. Through Xwayland it can, and the clipboard history, screen hints and
  // screenshot thumbnail need all three.
  if (deskflow::platform::isWayland() && !qEnvironmentVariableIsEmpty("DISPLAY") &&
      qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
    qputenv("QT_QPA_PLATFORM", "xcb");
  }
#endif

  QCoreApplication::setApplicationName(kAppName);
  QCoreApplication::setOrganizationName(kAppName);
  QCoreApplication::setApplicationVersion(kVersion);
  QCoreApplication::setOrganizationDomain(kOrgDomain); // used in prefix, can't be a url
  QGuiApplication::setDesktopFileName(kRevFqdnName);

  QApplication app(argc, argv);

  // Ensure the I18N object is made before strings
  QTextStream(stdout) << "initial language: " << I18N::currentLanguage() << '\n';

  // Add Command Line Options
  auto helpOption = QCommandLineOption({"h", "help"}, "Display Help on the command line");
  auto versionOption = QCommandLineOption({"v", "version"}, "Display version information");
  auto resetOption = QCommandLineOption("reset", "Reset all settings");
  auto clipboardOption = QCommandLineOption(
      deskflow::gui::clipboard::ClipboardHistory::kShowCommand,
      "Open clipboard history (bind this to a keyboard shortcut where apps cannot register global shortcuts)"
  );

  auto screenshotOption = QCommandLineOption(
      deskflow::gui::screenshot::ScreenshotTool::kCommand,
      "Take a screenshot (bind this to a keyboard shortcut where apps cannot register global shortcuts)"
  );

  QCommandLineParser parser;
  parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
  parser.addOption(helpOption);
  parser.addOption(versionOption);
  parser.addOption(resetOption);
  parser.addOption(clipboardOption);
  parser.addOption(screenshotOption);
  parser.parse(QCoreApplication::arguments());

  if (!parser.errorText().isEmpty()) {
    qCritical().noquote() << parser.errorText() << "\nUse --help for more information.";
    return s_exitArgs;
  }

  if (parser.isSet(helpOption)) {
    QTextStream(stdout) << kHeader << QStringLiteral("  %1\n\n").arg(kAppDescription)
                        << parser.helpText().replace(QApplication::applicationFilePath(), kAppId);
    return s_exitSuccess;
  }

  if (parser.isSet(versionOption)) {
    QTextStream(stdout) << kHeader << kCopyright << Qt::endl;
    return s_exitSuccess;
  }

  const auto shmId = QStringLiteral("%1-gui").arg(kAppId);
  // Create a shared memory segment with a unique key
  // This is to prevent a new instance from running if one is already running
  QSharedMemory sharedMemory(shmId);

  // Attempt to attach first and detach in order to clean up stale shm chunks
  // This can happen if the previous instance was killed or crashed
  if (sharedMemory.attach())
    sharedMemory.detach();

  // If we can create 1 byte of SHM we are the only instance. Right after "Quit & Reopen" the
  // old instance may still be on its way out (its window gone, no longer answering): give it a
  // few seconds to finish instead of calling ourselves a duplicate and quitting.
  bool onlyInstance = sharedMemory.create(1);
  for (int attempt = 0; !onlyInstance && attempt < 20; ++attempt) {
    QLocalSocket probe;
    probe.connectToServer(shmId, QLocalSocket::ReadWrite);
    if (probe.waitForConnected(500))
      break; // a running instance answers: really a duplicate
    QThread::msleep(250);
    if (sharedMemory.attach())
      sharedMemory.detach();
    onlyInstance = sharedMemory.create(1);
  }

  if (!onlyInstance) {
    // Ping the running instance to have it show itself, or run a command
    QLocalSocket socket;
    socket.connectToServer(shmId, QLocalSocket::ReadWrite);
    if (!socket.waitForConnected(3000)) {
      // If we can't connect to the other instance tell the user its running.
      // This should never happen but just incase we should show something
      QMessageBox::information(nullptr, kAppName, QObject::tr("%1 is already running").arg(kAppName));
    } else if (parser.isSet(clipboardOption)) {
      socket.write(deskflow::gui::clipboard::ClipboardHistory::kShowCommand.toUtf8() + '\n');
      socket.waitForBytesWritten(1000);
    } else if (parser.isSet(screenshotOption)) {
      socket.write(deskflow::gui::screenshot::ScreenshotTool::kCommand.toUtf8() + '\n');
      socket.waitForBytesWritten(1000);
    }
    socket.disconnectFromServer();
    return s_exitDuplicate;
  }

  // one look on every platform; also picks the icon set that matches the colour scheme
  deskflow::gui::theme::apply(app);

  qInstallMessageHandler(deskflow::gui::messages::messageHandler);
  qInfo("%s v%s", kAppName, kDisplayVersion);

#if defined(Q_OS_MACOS)

  if (app.applicationDirPath().startsWith("/Volumes/")) {
    QString msgBody = QStringLiteral(
        "Please drag %1 to the Applications folder, "
        "and open it from there."
    );
    QMessageBox::information(nullptr, kAppName, msgBody.arg(kAppName));
    return 1;
  }

  // Permissions (Accessibility, Input Monitoring, Screen Recording) are checked by the main
  // window, which opens on its Permissions page when one is missing or stale.
#endif

  // --no-reset
  if (parser.isSet(resetOption)) {
    diagnostic::clearSettings(false);
  }

  MainWindow mainWindow;
  mainWindow.open();

  if (parser.isSet(clipboardOption))
    QMetaObject::invokeMethod(&mainWindow, &MainWindow::showClipboardHistory, Qt::QueuedConnection);

  return QApplication::exec();
}
