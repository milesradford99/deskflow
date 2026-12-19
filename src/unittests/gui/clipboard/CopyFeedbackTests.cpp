/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CopyFeedbackTests.h"

#include "gui/clipboard/CopyFeedback.h"

#include <QImage>
#include <QMimeData>
#include <QUrl>

using namespace deskflow::gui::clipboard;
using State = CopyToast::State;

namespace {
CopyEvent textEvent(const QString &text, const QString &source = {})
{
  QMimeData mime;
  mime.setText(text);
  CopyEvent event;
  event.item = ClipboardMonitor::itemFromMimeData(&mime, nullptr);
  event.source = source;
  return event;
}

// longer than the hint's wait for the clipboard after a shortcut
constexpr int kAfterShortcutWindow = int(CopyFeedback::kShortcutWindowMs) + 300;
} // namespace

void CopyFeedbackTests::textPreview()
{
  QCOMPARE(CopyFeedback::textPreview(QStringLiteral("  one\n\ttwo  three \n")), QStringLiteral("one two three"));
  const auto preview = CopyFeedback::textPreview(QString(100, QLatin1Char('a')), 10);
  QCOMPARE(preview, QString(10, QLatin1Char('a')) + QChar(0x2026));
}

void CopyFeedbackTests::contentForKinds()
{
  auto content = CopyFeedback::contentFor(textEvent(QStringLiteral("hello\nworld")), false, false);
  QCOMPARE(content.state, State::Success);
  QCOMPARE(content.title, QStringLiteral("Copied · 11 characters"));
  QCOMPARE(content.detail, QStringLiteral("hello world"));

  content = CopyFeedback::contentFor(textEvent(QStringLiteral("x")), true, true);
  QCOMPARE(content.title, QStringLiteral("Cut · 1 character · same as before"));

  content = CopyFeedback::contentFor(textEvent(QStringLiteral("https://example.com/a")), false, false);
  QCOMPARE(content.title, QStringLiteral("Copied · Link"));
  QCOMPARE(content.detail, QStringLiteral("https://example.com/a"));

  content = CopyFeedback::contentFor(textEvent(QStringLiteral("#ff8800")), false, false);
  QCOMPARE(content.title, QStringLiteral("Copied · Color"));
  QCOMPARE(content.swatch, QColor(0xff, 0x88, 0x00));

  QMimeData files;
  files.setUrls(
      {QUrl::fromLocalFile(QStringLiteral("/tmp/a.txt")), QUrl::fromLocalFile(QStringLiteral("/tmp/dir/b.png"))}
  );
  CopyEvent filesEvent;
  filesEvent.item = ClipboardMonitor::itemFromMimeData(&files, nullptr);
  content = CopyFeedback::contentFor(filesEvent, false, false);
  QCOMPARE(content.title, QStringLiteral("Copied · 2 files"));
  QCOMPARE(content.detail, QStringLiteral("a.txt, b.png"));

  QImage image(640, 480, QImage::Format_ARGB32);
  image.fill(Qt::red);
  QMimeData imageMime;
  imageMime.setImageData(image);
  CopyEvent imageEvent;
  imageEvent.item = ClipboardMonitor::itemFromMimeData(&imageMime, nullptr);
  imageEvent.thumbnail = image.scaledToHeight(96);
  content = CopyFeedback::contentFor(imageEvent, false, false);
  QCOMPARE(content.title, QStringLiteral("Copied · Image 640 × 480"));
  QVERIFY(!content.thumbnail.isNull());

  QCOMPARE(
      CopyFeedback::withSource(QStringLiteral("Copied"), QStringLiteral("mac")), QStringLiteral("Copied · from mac")
  );
}

void CopyFeedbackTests::sensitiveAndUnknown()
{
  auto event = textEvent(QStringLiteral("hunter2"));
  event.sensitive = true;
  auto content = CopyFeedback::contentFor(event, false, false);
  QCOMPARE(content.title, QStringLiteral("Copied"));
  QVERIFY(!content.detail.contains(QStringLiteral("hunter2")));

  content = CopyFeedback::contentFor(CopyEvent{}, false, false);
  QCOMPARE(content.title, QStringLiteral("Copied"));
  QVERIFY(!content.detail.isEmpty());
}

void CopyFeedbackTests::disabledShowsNothing()
{
  CopyFeedback feedback(nullptr);
  feedback.handleCopied(textEvent(QStringLiteral("a")));
  feedback.shortcutPressed(false, QStringLiteral("Notes"));
  QTest::qWait(kAfterShortcutWindow);
  QVERIFY(!feedback.toast()->isShowing());
}

void CopyFeedbackTests::shortcutThenCopy()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.shortcutPressed(true, QStringLiteral("Notes"));
  feedback.handleCopied(textEvent(QStringLiteral("abc")));
  QVERIFY(feedback.toast()->isShowing());
  QCOMPARE(feedback.toast()->content().state, State::Success);
  QCOMPARE(feedback.toast()->content().title, QStringLiteral("Cut · 3 characters"));

  // the shortcut was answered, so no failure follows
  QTest::qWait(kAfterShortcutWindow);
  QVERIFY(feedback.toast()->content().state != State::Failure);
}

void CopyFeedbackTests::shortcutWithoutCopyFails()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.setSecureInputCheck([] { return false; });
  feedback.shortcutPressed(false, QStringLiteral("Notes"));
  QVERIFY(!feedback.toast()->isShowing());
  QTest::qWait(kAfterShortcutWindow);
  QVERIFY(feedback.toast()->isShowing());
  QCOMPARE(feedback.toast()->content().state, State::Failure);
  QCOMPARE(feedback.toast()->content().title, QStringLiteral("Copy didn't work"));
  QVERIFY(feedback.toast()->content().detail.contains(QStringLiteral("Notes")));
}

void CopyFeedbackTests::secureInputReason()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.setSecureInputCheck([] { return true; });
  feedback.shortcutPressed(false, QStringLiteral("Terminal"));
  QTest::qWait(kAfterShortcutWindow);
  QCOMPARE(feedback.toast()->content().state, State::Failure);
  QVERIFY(feedback.toast()->content().detail.contains(QStringLiteral("Secure input")));
}

void CopyFeedbackTests::lateCopyReplacesFailure()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.shortcutPressed(false, QStringLiteral("Excel"));
  QTest::qWait(kAfterShortcutWindow);
  QCOMPARE(feedback.toast()->content().state, State::Failure);
  feedback.handleCopied(textEvent(QStringLiteral("late")));
  QCOMPARE(feedback.toast()->content().state, State::Success);
}

void CopyFeedbackTests::failuresCanBeTurnedOff()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.setFailuresEnabled(false);
  feedback.shortcutPressed(false, QStringLiteral("Notes"));
  QTest::qWait(kAfterShortcutWindow);
  QVERIFY(!feedback.toast()->isShowing());
}

void CopyFeedbackTests::sameContentFromAnotherComputerIsQuiet()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.handleCopied(textEvent(QStringLiteral("same")));
  QTest::qWait(CopyFeedback::kSuccessLifetimeMs + 100);
  QVERIFY(!feedback.toast()->isShowing());

  // known source straight away
  feedback.handleCopied(textEvent(QStringLiteral("same"), QStringLiteral("pc")));
  QVERIFY(!feedback.toast()->isShowing());

  // source known a moment later
  feedback.handleCopied(textEvent(QStringLiteral("same")));
  feedback.handleSourceResolved(QStringLiteral("pc"));
  QTest::qWait(int(CopyFeedback::kHoldUnchangedMs) + 100);
  QVERIFY(!feedback.toast()->isShowing());
}

void CopyFeedbackTests::sameContentHereIsShownAfterAMoment()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.handleCopied(textEvent(QStringLiteral("same")));
  QTest::qWait(CopyFeedback::kSuccessLifetimeMs + 100);
  feedback.handleCopied(textEvent(QStringLiteral("same")));
  QVERIFY(!feedback.toast()->isShowing());
  QTest::qWait(int(CopyFeedback::kHoldUnchangedMs) + 100);
  QVERIFY(feedback.toast()->isShowing());
  QVERIFY(feedback.toast()->content().title.endsWith(QStringLiteral("same as before")));

  // with the shortcut it is shown at once
  feedback.shortcutPressed(false, {});
  feedback.handleCopied(textEvent(QStringLiteral("same")));
  QVERIFY(feedback.toast()->isShowing());
}

void CopyFeedbackTests::remoteCopyRightAfterLocalWarns()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.handleCopied(textEvent(QStringLiteral("mine")));
  feedback.handleCopied(textEvent(QStringLiteral("theirs"), QStringLiteral("pc")));
  QCOMPARE(feedback.toast()->content().state, State::Warning);
  QVERIFY(feedback.toast()->content().detail.contains(QStringLiteral("pc")));

  // the same, with the source known only after the change
  CopyFeedback later(nullptr);
  later.setEnabled(true);
  later.handleCopied(textEvent(QStringLiteral("mine")));
  later.handleCopied(textEvent(QStringLiteral("theirs")));
  QCOMPARE(later.toast()->content().state, State::Success);
  later.handleSourceResolved(QStringLiteral("pc"));
  QCOMPARE(later.toast()->content().state, State::Warning);
}

void CopyFeedbackTests::sourceKnownLaterIsAdded()
{
  CopyFeedback feedback(nullptr);
  feedback.setEnabled(true);
  feedback.handleCopied(textEvent(QStringLiteral("hello")));
  feedback.handleSourceResolved(QStringLiteral("mac"));
  QCOMPARE(feedback.toast()->content().state, State::Success);
  QCOMPARE(feedback.toast()->content().title, QStringLiteral("Copied · 5 characters · from mac"));
}

QTEST_MAIN(CopyFeedbackTests)
