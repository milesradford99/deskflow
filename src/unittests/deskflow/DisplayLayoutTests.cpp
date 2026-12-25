/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayLayoutTests.h"

#include "deskflow/DisplayLayout.h"

using deskflow::DisplayLayout;
using deskflow::DisplayRect;

namespace {
// a wide monitor with a narrower one below it, not lined up with either side
const DisplayRect kTop{0, 0, 2560, 1440};
const DisplayRect kBottom{300, 1440, 1920, 1080};
const DisplayRect kBox{0, 0, 2560, 2520};

DisplayLayout stacked()
{
  return DisplayLayout({kTop, kBottom});
}
} // namespace

void DisplayLayoutTests::empty_changesNothing()
{
  DisplayLayout layout;
  QVERIFY(layout.isEmpty());
  int32_t x = 2219;
  int32_t y = 2000;
  layout.toBoxEdges(kBox, 1, x, y);
  layout.clamp(x, y);
  QCOMPARE(x, 2219);
  QCOMPARE(y, 2000);
}

void DisplayLayoutTests::stacked_eachRowEndsAtItsDisplay()
{
  const auto layout = stacked();
  const auto top = layout.edgesAt(1000, 500);
  QCOMPARE(top.left, 0);
  QCOMPARE(top.right, 2560);

  const auto bottom = layout.edgesAt(1000, 2000);
  QCOMPARE(bottom.left, 300);
  QCOMPARE(bottom.right, 2220);
}

void DisplayLayoutTests::stacked_columnRunsThroughBoth()
{
  const auto layout = stacked();
  const auto middle = layout.edgesAt(1000, 500);
  QCOMPARE(middle.top, 0);
  QCOMPARE(middle.bottom, 2520);

  // beyond the lower display the column ends with the upper one
  const auto side = layout.edgesAt(2400, 500);
  QCOMPARE(side.top, 0);
  QCOMPARE(side.bottom, 1440);
}

void DisplayLayoutTests::sideBySide_rowRunsThroughBoth()
{
  const DisplayLayout layout({{0, 0, 1920, 1080}, {1920, 200, 1280, 800}});
  const auto edges = layout.edgesAt(100, 500);
  QCOMPARE(edges.left, 0);
  QCOMPARE(edges.right, 3200);

  // above the smaller display the row ends with the first one
  const auto high = layout.edgesAt(100, 50);
  QCOMPARE(high.right, 1920);
}

void DisplayLayoutTests::toBoxEdges_narrowLowerDisplayReachesRightEdge()
{
  const auto layout = stacked();
  int32_t x = 2219; // as far right as the lower display goes
  int32_t y = 2000;
  layout.toBoxEdges(kBox, 1, x, y);
  QCOMPARE(x, 2559);
  QCOMPARE(y, 2000);
}

void DisplayLayoutTests::toBoxEdges_awayFromEdgeUnchanged()
{
  const auto layout = stacked();
  int32_t x = 2000;
  int32_t y = 2000;
  layout.toBoxEdges(kBox, 1, x, y);
  QCOMPARE(x, 2000);
  QCOMPARE(y, 2000);
}

void DisplayLayoutTests::toBoxEdges_widestDisplayUnchanged()
{
  const auto layout = stacked();
  int32_t x = 2559;
  int32_t y = 500;
  layout.toBoxEdges(kBox, 1, x, y);
  QCOMPARE(x, 2559);
  QCOMPARE(y, 500);

  // the upper display's bottom edge next to the lower display is an inner edge... but
  // beyond the lower one it is an outer edge of the column
  x = 2400;
  y = 1439;
  layout.toBoxEdges(kBox, 1, x, y);
  QCOMPARE(x, 2400);
  QCOMPARE(y, 2519);
}

void DisplayLayoutTests::toBoxEdges_leftEdge()
{
  const auto layout = stacked();
  int32_t x = 300;
  int32_t y = 2000;
  layout.toBoxEdges(kBox, 1, x, y);
  QCOMPARE(x, 0);
}

void DisplayLayoutTests::clamp_keepsRowWhenComingInSideways()
{
  const auto layout = stacked();
  // coming back from a computer on the right, low down
  int32_t x = 2559;
  int32_t y = 1450; // closer to the upper display, but its row is the lower one's
  layout.clamp(x, y);
  QCOMPARE(x, 2219);
  QCOMPARE(y, 1450);
}

void DisplayLayoutTests::clamp_pointOnDisplayUnchanged()
{
  const auto layout = stacked();
  int32_t x = 2559;
  int32_t y = 100;
  layout.clamp(x, y);
  QCOMPARE(x, 2559);
  QCOMPARE(y, 100);
}

void DisplayLayoutTests::clamp_nearestCorner()
{
  const DisplayLayout layout({{0, 0, 100, 100}, {200, 200, 100, 100}});
  int32_t x = 150;
  int32_t y = 140;
  layout.clamp(x, y);
  QCOMPARE(x, 99);
  QCOMPARE(y, 99);
}

QTEST_MAIN(DisplayLayoutTests)
