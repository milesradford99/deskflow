/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class CopyFeedbackTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void textPreview();
  void contentForKinds();
  void sensitiveAndUnknown();
  void disabledShowsNothing();
  void shortcutThenCopy();
  void shortcutWithoutCopyFails();
  void secureInputReason();
  void lateCopyReplacesFailure();
  void failuresCanBeTurnedOff();
  void sameContentFromAnotherComputerIsQuiet();
  void sameContentHereIsShownAfterAMoment();
  void remoteCopyRightAfterLocalWarns();
  void sourceKnownLaterIsAdded();
};
