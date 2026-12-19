/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CopyFeedback.h"

#include <QFileInfo>
#include <QTimer>
#include <QUrl>

#if defined(Q_OS_MACOS)
#include "gui/OSXHelpers.h"
#endif

namespace deskflow::gui::clipboard {

namespace {

const auto kSeparator = QStringLiteral(" · ");

QString fileName(const QString &url)
{
  const QUrl parsed(url);
  const auto path = parsed.isLocalFile() ? parsed.toLocalFile() : url;
  const auto name = QFileInfo(path).fileName();
  return name.isEmpty() ? path : name;
}

} // namespace

CopyFeedback::CopyFeedback(ClipboardMonitor *monitor, QObject *parent)
    : QObject(parent),
      m_monitor(monitor),
      m_toast(new CopyToast()), // NOSONAR - no parent so it isn't hidden with the main window; deleted below
      m_poll(new QTimer(this)),
      m_hold(new QTimer(this))
{
#if defined(Q_OS_MACOS)
  m_secureInput = [] { return macSecureInputEnabled(); };
#else
  m_secureInput = [] { return false; };
#endif

  m_poll->setInterval(50);
  connect(m_poll, &QTimer::timeout, this, &CopyFeedback::pollPending);
  m_hold->setSingleShot(true);
  m_hold->setInterval(int(kHoldUnchangedMs));
  connect(m_hold, &QTimer::timeout, this, &CopyFeedback::showHeld);

  if (m_monitor) {
    connect(m_monitor, &ClipboardMonitor::copied, this, &CopyFeedback::handleCopied);
    connect(m_monitor, &ClipboardMonitor::copySourceResolved, this, &CopyFeedback::handleSourceResolved);
  }
}

CopyFeedback::~CopyFeedback()
{
  delete m_toast;
}

void CopyFeedback::setEnabled(bool enabled)
{
  if (m_enabled == enabled)
    return;
  m_enabled = enabled;
  if (m_monitor)
    m_monitor->setNotifyEnabled(enabled);
  if (!enabled) {
    m_pending = false;
    m_poll->stop();
    m_hold->stop();
    m_held.reset();
  }
}

void CopyFeedback::setFailuresEnabled(bool enabled)
{
  m_failures = enabled;
}

void CopyFeedback::showPreview()
{
  CopyEvent event;
  HistoryItem item;
  item.kind = ItemKind::Text;
  item.text = tr("Hello from Deskflow! Copy anything to see it here.");
  event.item = item;
  m_toast->present(contentFor(event, false, false), kProblemLifetimeMs);
}

void CopyFeedback::shortcutPressed(bool cut, const QString &appName)
{
  if (!m_enabled)
    return;
  m_pending = true;
  m_pendingCut = cut;
  m_pendingApp = appName;
  m_failureShown = false;
  m_shortcutTimer.start();
  m_poll->start();
}

void CopyFeedback::pollPending()
{
  if (!m_pending) {
    m_poll->stop();
    return;
  }

  // may report the change right away, which clears m_pending
  if (m_monitor)
    m_monitor->checkNow();
  if (!m_pending)
    return;

  if (m_shortcutTimer.elapsed() < kShortcutWindowMs)
    return;

  m_pending = false;
  m_poll->stop();
  if (!m_failures)
    return;
  m_failureShown = true;
  m_current.reset();
  m_toast->present(failureContent(m_pendingCut, m_pendingApp, m_secureInput && m_secureInput()), kProblemLifetimeMs);
}

void CopyFeedback::handleCopied(const CopyEvent &event)
{
  if (!m_enabled)
    return;

  Shown shown;
  shown.event = event;
  if (m_pending) {
    shown.fromShortcut = true;
    shown.cut = m_pendingCut;
    m_pending = false;
    m_poll->stop();
  } else if (m_failureShown && m_shortcutTimer.isValid() && m_shortcutTimer.elapsed() < kLateWindowMs) {
    // the app was slow: the copy did work after all
    shown.fromShortcut = true;
    shown.cut = m_pendingCut;
  }
  m_failureShown = false;

  const QByteArray hash = event.item.has_value() ? event.item->hash : QByteArray();
  shown.unchanged = !hash.isEmpty() && hash == m_lastHash;
  shown.sincePreviousLocal = m_lastLocalCopy.isValid() ? m_lastLocalCopy.elapsed() : -1;
  const bool local = event.source.isEmpty();

  // a newer change supersedes one that was still being held back
  m_hold->stop();
  m_held.reset();

  if (shown.unchanged && !shown.fromShortcut) {
    if (!local) {
      // Deskflow passing round what is already here: nothing new to tell
      remember(hash, false);
      return;
    }
    // maybe it is: wait a moment for the source to show up
    m_held = shown;
    m_hold->start();
    remember(hash, true);
    return;
  }

  present(shown);
  remember(hash, local);
}

void CopyFeedback::handleSourceResolved(const QString &source)
{
  if (!m_enabled || source.isEmpty())
    return;

  // the change came from another computer, after all
  m_lastLocalCopy.invalidate();

  if (m_held.has_value()) {
    m_hold->stop();
    m_held.reset();
    return;
  }

  if (!m_current.has_value() || !m_current->event.source.isEmpty())
    return;
  m_current->event.source = source;
  if (!m_toast->isShowing())
    return;

  if (!m_current->fromShortcut && !m_current->unchanged && m_current->sincePreviousLocal >= 0 &&
      m_current->sincePreviousLocal < kOverwriteWindowMs) {
    m_toast->present(overwriteContent(source), kProblemLifetimeMs);
    return;
  }
  m_toast->setTitle(withSource(contentFor(m_current->event, m_current->cut, m_current->unchanged).title, source));
}

void CopyFeedback::showHeld()
{
  if (!m_held.has_value())
    return;
  const auto shown = *m_held;
  m_held.reset();
  present(shown);
}

void CopyFeedback::present(const Shown &shown)
{
  m_current = shown;
  const auto &source = shown.event.source;

  if (!source.isEmpty() && !shown.fromShortcut && !shown.unchanged && shown.sincePreviousLocal >= 0 &&
      shown.sincePreviousLocal < kOverwriteWindowMs) {
    m_toast->present(overwriteContent(source), kProblemLifetimeMs);
    return;
  }

  auto content = contentFor(shown.event, shown.cut, shown.unchanged);
  content.title = withSource(content.title, source);
  m_toast->present(content, kSuccessLifetimeMs);
}

void CopyFeedback::remember(const QByteArray &hash, bool local)
{
  if (!hash.isEmpty())
    m_lastHash = hash;
  if (local)
    m_lastLocalCopy.start();
  else
    m_lastLocalCopy.invalidate();
}

QString CopyFeedback::textPreview(const QString &text, int maxChars)
{
  // one line: newlines and runs of spaces become a single space
  auto line = text.simplified();
  if (line.size() > maxChars) {
    line.truncate(maxChars);
    line.append(QChar(0x2026));
  }
  return line;
}

QString CopyFeedback::withSource(const QString &title, const QString &source)
{
  if (source.isEmpty())
    return title;
  return title + kSeparator + tr("from %1").arg(source);
}

CopyToast::Content CopyFeedback::contentFor(const CopyEvent &event, bool cut, bool unchanged)
{
  CopyToast::Content content;
  content.state = CopyToast::State::Success;
  const QString verb = cut ? tr("Cut") : tr("Copied");
  content.title = verb;

  if (event.sensitive) {
    content.detail = tr("Marked as a password or secret, so it is not shown");
  } else if (!event.item.has_value()) {
    content.detail = tr("Content that can't be previewed");
  } else {
    const auto &item = *event.item;
    switch (item.kind) {
    case ItemKind::Link:
      content.title += kSeparator + tr("Link");
      content.detail = textPreview(item.text, 120);
      break;

    case ItemKind::Color:
      content.title += kSeparator + tr("Color");
      content.detail = item.text.trimmed();
      content.swatch = QColor::fromString(item.text.trimmed());
      break;

    case ItemKind::Image:
      content.title += kSeparator;
      if (item.imageSize.isValid())
        content.title += tr("Image %1 × %2").arg(item.imageSize.width()).arg(item.imageSize.height());
      else
        content.title += tr("Image");
      content.thumbnail = event.thumbnail;
      break;

    case ItemKind::Files: {
      const auto count = item.urls.size();
      QStringList names;
      for (const auto &url : item.urls) {
        names.append(fileName(url));
        if (names.size() == 5)
          break;
      }
      content.title += kSeparator + (count == 1 ? tr("1 file") : tr("%1 files").arg(count));
      content.detail = names.join(QStringLiteral(", "));
      if (count > names.size())
        content.detail += QStringLiteral(", ") + QChar(0x2026);
      break;
    }

    case ItemKind::Text:
    default: {
      const auto count = item.text.toUcs4().size();
      content.title += kSeparator + (count == 1 ? tr("1 character") : tr("%1 characters").arg(count));
      content.detail = textPreview(item.text);
      break;
    }
    }
  }

  if (unchanged)
    content.title += kSeparator + tr("same as before");
  return content;
}

CopyToast::Content CopyFeedback::failureContent(bool cut, const QString &appName, bool secureInput)
{
  CopyToast::Content content;
  content.state = CopyToast::State::Failure;
  content.wrapDetail = true;
  content.title = cut ? tr("Cut didn't work") : tr("Copy didn't work");
  const QString app = appName.isEmpty() ? tr("this app") : appName;
  if (secureInput) {
    content.detail =
        tr("Secure input is on (a password field or Secure Keyboard Entry); %1 may block copying").arg(app);
  } else {
    content.detail =
        tr("The clipboard didn't change in %1: nothing was selected, or it can't be copied there").arg(app);
  }
  return content;
}

CopyToast::Content CopyFeedback::overwriteContent(const QString &source)
{
  CopyToast::Content content;
  content.state = CopyToast::State::Warning;
  content.wrapDetail = true;
  content.title = tr("Your copy was replaced");
  content.detail = tr("%1 shared its clipboard right after, so that is what will paste now").arg(source);
  return content;
}

} // namespace deskflow::gui::clipboard
