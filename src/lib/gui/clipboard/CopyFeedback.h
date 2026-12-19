/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "ClipboardMonitor.h"
#include "gui/widgets/CopyToast.h"

#include <QElapsedTimer>
#include <QObject>
#include <functional>
#include <optional>

class QTimer;

namespace deskflow::gui::clipboard {

/**
 * @brief Shows a hint on screen each time something is copied, and when a copy silently fails.
 *
 * Any clipboard change counts as a copy, however it was made (a shortcut, a context menu, an app,
 * or Deskflow bringing another computer's clipboard). A failed copy can only be noticed when the
 * copy shortcut is seen: shortcutPressed() starts a short wait for the clipboard to change, and a
 * failure hint with the likely reason is shown if it doesn't. On macOS the shortcut comes from a
 * key monitor; elsewhere only successful copies are shown.
 */
class CopyFeedback : public QObject
{
  Q_OBJECT

public:
  //! How long a copy shortcut may take to change the clipboard before it counts as failed.
  static constexpr qint64 kShortcutWindowMs = 1000;
  //! A change this soon after a failure hint replaces it with a success (some apps write late).
  static constexpr qint64 kLateWindowMs = 4000;
  //! Another computer's clipboard arriving this soon after a local copy replaced it.
  static constexpr qint64 kOverwriteWindowMs = 2000;
  //! Unchanged content is held this long in case it turns out to be Deskflow re-syncing it.
  static constexpr qint64 kHoldUnchangedMs = 400;
  static constexpr int kSuccessLifetimeMs = 1500;
  static constexpr int kProblemLifetimeMs = 3000;

  explicit CopyFeedback(ClipboardMonitor *monitor, QObject *parent = nullptr);
  ~CopyFeedback() override;

  void setEnabled(bool enabled);
  void setFailuresEnabled(bool enabled);

  //! Show an example hint (the settings page's "Try It").
  void showPreview();

  //! The copy (or cut) shortcut was pressed in `appName`.
  void shortcutPressed(bool cut, const QString &appName);

  //! For tests: decide whether secure keyboard input is on.
  void setSecureInputCheck(std::function<bool()> check)
  {
    m_secureInput = std::move(check);
  }

  const CopyToast *toast() const
  {
    return m_toast;
  }

  // Helpers exposed for unit tests.
  static CopyToast::Content contentFor(const CopyEvent &event, bool cut, bool unchanged);
  static CopyToast::Content failureContent(bool cut, const QString &appName, bool secureInput);
  static CopyToast::Content overwriteContent(const QString &source);
  static QString textPreview(const QString &text, int maxChars = 60);
  static QString withSource(const QString &title, const QString &source);

  //! Feed a clipboard change, as ClipboardMonitor::copied() does.
  void handleCopied(const CopyEvent &event);
  //! Feed the late-known source of the last change, as ClipboardMonitor::copySourceResolved() does.
  void handleSourceResolved(const QString &source);

private:
  struct Shown
  {
    CopyEvent event;
    bool cut = false;
    bool unchanged = false;
    bool fromShortcut = false;
    //! Milliseconds since the previous copy made on this computer, -1 when there was none.
    qint64 sincePreviousLocal = -1;
  };

  void pollPending();
  void showHeld();
  void present(const Shown &shown);
  void remember(const QByteArray &hash, bool local);

  ClipboardMonitor *m_monitor;
  CopyToast *m_toast;
  QTimer *m_poll;
  QTimer *m_hold;
  bool m_enabled = false;
  bool m_failures = true;
  std::function<bool()> m_secureInput;

  // the last copy shortcut
  bool m_pending = false;
  bool m_pendingCut = false;
  QString m_pendingApp;
  QElapsedTimer m_shortcutTimer;
  bool m_failureShown = false;

  // the last clipboard change
  QByteArray m_lastHash;
  QElapsedTimer m_lastLocalCopy;
  std::optional<Shown> m_current;
  std::optional<Shown> m_held;
};

} // namespace deskflow::gui::clipboard
