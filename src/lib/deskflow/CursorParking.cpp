/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/CursorParking.h"

#include <cstdlib>

namespace deskflow {

void CursorParking::park(Point from, Point parking)
{
  m_parkX = parking.x;
  m_parkY = parking.y;
  m_warpX = parking.x - from.x;
  m_warpY = parking.y - from.y;
  m_warpPending = std::abs(m_warpX.load()) + std::abs(m_warpY.load()) >= kMinWarpCorrection;
  m_parked = true;
}

void CursorParking::unpark()
{
  m_parked = false;
  m_warpPending = false;
}

bool CursorParking::hasDrifted(Point current) const
{
  if (!m_parked)
    return false;
  return std::abs(current.x - m_parkX.load()) > kDriftTolerance ||
         std::abs(current.y - m_parkY.load()) > kDriftTolerance;
}

bool CursorParking::correctWarpDelta(int32_t &dx, int32_t &dy)
{
  // only ever the first motion after a warp
  if (!m_warpPending.exchange(false))
    return false;

  const int32_t cx = dx - m_warpX.load();
  const int32_t cy = dy - m_warpY.load();
  // the system may or may not count the warp as motion: only correct a delta that
  // clearly contains it, so a delta without it is never bent the other way
  if (std::abs(cx) + std::abs(cy) >= std::abs(dx) + std::abs(dy))
    return false;
  if (std::abs(cx) + std::abs(cy) > (std::abs(dx) + std::abs(dy)) / 2)
    return false;

  dx = cx;
  dy = cy;
  return true;
}

} // namespace deskflow
