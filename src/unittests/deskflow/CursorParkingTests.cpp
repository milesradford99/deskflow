/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CursorParkingTests.h"

#include "deskflow/CursorParking.h"

using deskflow::CursorParking;

void CursorParkingTests::unparked_neverDrifts()
{
  CursorParking parking;
  QVERIFY(!parking.isParked());
  QVERIFY(!parking.hasDrifted({500, 500}));
}

void CursorParkingTests::parked_stillAtPoint_hasNotDrifted()
{
  CursorParking parking;
  parking.park({0, 1079}, {960, 540});
  QVERIFY(parking.isParked());
  QCOMPARE(parking.parkingPoint().x, 960);
  QCOMPARE(parking.parkingPoint().y, 540);
  QVERIFY(!parking.hasDrifted({960, 540}));
  // rounding of the reported position is not motion
  QVERIFY(!parking.hasDrifted({961, 539}));
}

void CursorParkingTests::parked_movedAway_hasDrifted()
{
  CursorParking parking;
  parking.park({0, 1079}, {960, 540});
  QVERIFY(parking.hasDrifted({1000, 540}));
  QVERIFY(parking.hasDrifted({960, 520}));
}

void CursorParkingTests::unpark_forgetsParking()
{
  CursorParking parking;
  parking.park({0, 0}, {960, 540});
  parking.unpark();
  QVERIFY(!parking.isParked());
  QVERIFY(!parking.hasDrifted({0, 0}));
}

void CursorParkingTests::warpDelta_isRemovedOnce()
{
  CursorParking parking;
  parking.park({1919, 300}, {960, 540}); // warp of -959,+240

  int32_t dx = -959 + 4;
  int32_t dy = 240 - 1;
  QVERIFY(parking.correctWarpDelta(dx, dy));
  QCOMPARE(dx, 4);
  QCOMPARE(dy, -1);

  // the next one is plain motion again, even if it looks like the warp
  dx = -959;
  dy = 240;
  QVERIFY(!parking.correctWarpDelta(dx, dy));
  QCOMPARE(dx, -959);
  QCOMPARE(dy, 240);
}

void CursorParkingTests::warpDelta_plainMotionIsKept()
{
  CursorParking parking;
  parking.park({1919, 300}, {960, 540});

  // the system did not count the warp: the first delta is just the hand on the mouse
  int32_t dx = 6;
  int32_t dy = 0;
  QVERIFY(!parking.correctWarpDelta(dx, dy));
  QCOMPARE(dx, 6);
  QCOMPARE(dy, 0);
}

void CursorParkingTests::warpDelta_smallWarpIsIgnored()
{
  CursorParking parking;
  parking.park({958, 541}, {960, 540});

  int32_t dx = 2;
  int32_t dy = -1;
  QVERIFY(!parking.correctWarpDelta(dx, dy));
  QCOMPARE(dx, 2);
  QCOMPARE(dy, -1);
}

void CursorParkingTests::warpDelta_clearedByUnpark()
{
  CursorParking parking;
  parking.park({1919, 300}, {960, 540});
  parking.unpark();

  int32_t dx = -959;
  int32_t dy = 240;
  QVERIFY(!parking.correctWarpDelta(dx, dy));
  QCOMPARE(dx, -959);
}

QTEST_MAIN(CursorParkingTests)
