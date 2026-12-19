/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class CursorParkingTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void unparked_neverDrifts();
  void parked_stillAtPoint_hasNotDrifted();
  void parked_movedAway_hasDrifted();
  void unpark_forgetsParking();
  void warpDelta_isRemovedOnce();
  void warpDelta_plainMotionIsKept();
  void warpDelta_smallWarpIsIgnored();
  void warpDelta_clearedByUnpark();
};
