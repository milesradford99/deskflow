/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QString>

#include <functional>

void requestOSXNotificationPermission();
bool isOSXDevelopmentBuild();
bool showOSXNotification(const QString &title, const QString &body);
bool isOSXInterfaceStyleDark();
void forceAppActive();
void macOSNativeHide();
class QWidget;
/// Bring an overlay window to the front without activating the app (QWidget::raise() activates
/// the whole app on macOS, which also brings the main window forward).
void macOSOrderFrontWithoutActivating(QWidget *window);
/**
 * @brief Decide what a native quit (Cmd+Q, the app menu, the Dock, another app) does.
 * @param shouldQuit Gets true when another app asked us to quit (System Settings' "Quit &
 * Reopen" after a permission change, an installer, logout): that must really quit, without
 * hiding to the tray or showing a dialog, or the other app waits on a process that never exits.
 * Return false to cancel the quit.
 */
void installQuitHandler(std::function<bool(bool fromAnotherApp)> shouldQuit);

/// NSPasteboard change count, increments every time the general pasteboard changes.
long macPasteboardChangeCount();
/// True when the general pasteboard carries a concealed/transient marker (password managers).
bool macPasteboardIsConcealed();
/// True when this app may record the screen (needed for screenshots that show other apps' windows).
bool macScreenCaptureAllowed();
/// Ask for screen recording access; macOS shows its prompt only the first time.
void macRequestScreenCaptureAccess();

/**
 * @brief Call back whenever Cmd+C or Cmd+X is pressed in any app.
 * Needs Accessibility access; without it nothing is reported. Installed once, later calls replace the callback.
 * @param pressed Gets true for Cmd+X (cut) and false for Cmd+C (copy), with the name of the frontmost app.
 */
void macMonitorCopyShortcuts(std::function<void(bool cut, const QString &appName)> pressed);
/// True while an app has secure keyboard input on (a password field, Terminal's Secure Keyboard Entry).
bool macSecureInputEnabled();
/// Let an overlay window float over every Space and over full-screen apps, above normal windows.
void macMakeFloatingOverlay(QWidget *window);
