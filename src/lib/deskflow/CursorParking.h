/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <atomic>
#include <cstdint>

namespace deskflow {

/**
 * @brief Where the cursor waits while another computer has it, and how to tell it got loose.
 *
 * Only one computer may show the cursor. When it leaves a computer, the cursor there is
 * hidden and parked at a safe point (the middle of the main display): macOS refuses to
 * hide a cursor that sits over the Dock or the menu bar, which is where an edge crossing
 * often leaves it. While away, the cursor must stay at that point; if it has moved, some
 * other program let it go (app switch, Mission Control, full screen menu bar...) and it
 * has to be parked and hidden again.
 *
 * Warping the cursor to the parking point can show up as one big jump in the raw motion
 * deltas of the next mouse event; correctWarpDelta() takes it back out.
 *
 * The motion side (correctWarpDelta) may run on another thread than the rest.
 */
class CursorParking
{
public:
  struct Point
  {
    int32_t x = 0;
    int32_t y = 0;
  };

  //! How far the cursor may be from the parking point before it counts as loose.
  static constexpr int32_t kDriftTolerance = 2;
  //! Smaller warps than this are not worth correcting.
  static constexpr int32_t kMinWarpCorrection = 8;

  //! The cursor is about to be warped from \p from to \p parking and kept there.
  void park(Point from, Point parking);

  //! The cursor is back on this computer: it may go anywhere.
  void unpark();

  bool isParked() const
  {
    return m_parked.load();
  }

  Point parkingPoint() const
  {
    return {m_parkX.load(), m_parkY.load()};
  }

  //! Whether a parked cursor is no longer where it was put.
  bool hasDrifted(Point current) const;

  /**
   * @brief Removes the parking warp from the first motion after parking.
   * @return true if \p dx / \p dy were changed.
   */
  bool correctWarpDelta(int32_t &dx, int32_t &dy);

private:
  std::atomic<bool> m_parked{false};
  std::atomic<int32_t> m_parkX{0};
  std::atomic<int32_t> m_parkY{0};
  std::atomic<bool> m_warpPending{false};
  std::atomic<int32_t> m_warpX{0};
  std::atomic<int32_t> m_warpY{0};
};

} // namespace deskflow
