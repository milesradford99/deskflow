/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class DisplayLayoutTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void empty_changesNothing();
  void stacked_eachRowEndsAtItsDisplay();
  void stacked_columnRunsThroughBoth();
  void sideBySide_rowRunsThroughBoth();
  void toBoxEdges_narrowLowerDisplayReachesRightEdge();
  void toBoxEdges_awayFromEdgeUnchanged();
  void toBoxEdges_widestDisplayUnchanged();
  void toBoxEdges_leftEdge();
  void clamp_keepsRowWhenComingInSideways();
  void clamp_pointOnDisplayUnchanged();
  void clamp_nearestCorner();
};
