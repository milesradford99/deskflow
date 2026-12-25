/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstdint>
#include <vector>

namespace deskflow {

struct DisplayRect
{
  int32_t x = 0;
  int32_t y = 0;
  int32_t w = 0;
  int32_t h = 0;
};

/**
 * @brief The displays of one computer, for finding the edges the cursor can leave by.
 *
 * A computer's shape is the box around all its displays. With displays of different sizes
 * (two stacked monitors, a laptop below a wider monitor...) parts of that box hold no
 * display, and the cursor can never reach its edge there: only the display that touches
 * the box's edge could cross to the computer next to it. Here the edge is wherever the
 * displays end, row by row and column by column.
 */
class DisplayLayout
{
public:
  //! Edges of the displays around a point; right and bottom are exclusive.
  struct Edges
  {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;
  };

  DisplayLayout() = default;
  explicit DisplayLayout(std::vector<DisplayRect> displays);

  bool isEmpty() const
  {
    return m_displays.empty();
  }

  /**
   * @brief Where the displays end around \p x, \p y.
   *
   * Left and right are where the row through \p y stops when walked from \p x across
   * displays that touch; top and bottom the same for the column through \p x. A point
   * outside every display is first moved onto the nearest one.
   */
  Edges edgesAt(int32_t x, int32_t y) const;

  /**
   * @brief Moves \p x, \p y onto a display if it is off all of them.
   *
   * A row with a display on it keeps its y (the cursor came in sideways), a column with
   * one keeps its x; otherwise the nearest point of any display.
   */
  void clamp(int32_t &x, int32_t &y) const;

  /**
   * @brief Turns a point near the displays' own edge into the same point near the box edge.
   *
   * \p box is the computer's shape. If \p x / \p y is within \p zone of where its row or
   * column of displays ends, it is moved by the distance from there to the box's edge, so
   * code that only knows the box sees the cursor at its edge.
   */
  void toBoxEdges(const DisplayRect &box, int32_t zone, int32_t &x, int32_t &y) const;

private:
  int indexAt(int32_t x, int32_t y) const;

  std::vector<DisplayRect> m_displays;
};

} // namespace deskflow
