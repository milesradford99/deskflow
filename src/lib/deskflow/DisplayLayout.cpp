/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/DisplayLayout.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace deskflow {

namespace {

bool spansRow(const DisplayRect &d, int32_t y)
{
  return y >= d.y && y < d.y + d.h;
}

bool spansColumn(const DisplayRect &d, int32_t x)
{
  return x >= d.x && x < d.x + d.w;
}

int64_t distanceOutside(int32_t v, int32_t start, int32_t length)
{
  if (v < start)
    return int64_t{start} - v;
  if (v >= start + length)
    return int64_t{v} - (start + length - 1);
  return 0;
}

} // namespace

DisplayLayout::DisplayLayout(std::vector<DisplayRect> displays) : m_displays(std::move(displays))
{
  std::erase_if(m_displays, [](const DisplayRect &d) { return d.w <= 0 || d.h <= 0; });
}

int DisplayLayout::indexAt(int32_t x, int32_t y) const
{
  for (int i = 0; i < static_cast<int>(m_displays.size()); ++i) {
    if (spansRow(m_displays[i], y) && spansColumn(m_displays[i], x))
      return i;
  }
  return -1;
}

void DisplayLayout::clamp(int32_t &x, int32_t &y) const
{
  if (m_displays.empty() || indexAt(x, y) >= 0)
    return;

  // came in sideways: keep the row if some display has it
  const DisplayRect *best = nullptr;
  int64_t bestDistance = std::numeric_limits<int64_t>::max();
  for (const auto &d : m_displays) {
    if (const auto distance = distanceOutside(x, d.x, d.w); spansRow(d, y) && distance < bestDistance) {
      best = &d;
      bestDistance = distance;
    }
  }
  if (best != nullptr) {
    x = std::clamp(x, best->x, best->x + best->w - 1);
    return;
  }

  // came in from above or below: keep the column
  for (const auto &d : m_displays) {
    if (const auto distance = distanceOutside(y, d.y, d.h); spansColumn(d, x) && distance < bestDistance) {
      best = &d;
      bestDistance = distance;
    }
  }
  if (best != nullptr) {
    y = std::clamp(y, best->y, best->y + best->h - 1);
    return;
  }

  // in no display's row or column: the nearest corner
  for (const auto &d : m_displays) {
    const auto dx = distanceOutside(x, d.x, d.w);
    const auto dy = distanceOutside(y, d.y, d.h);
    if (const auto distance = dx * dx + dy * dy; distance < bestDistance) {
      best = &d;
      bestDistance = distance;
    }
  }
  x = std::clamp(x, best->x, best->x + best->w - 1);
  y = std::clamp(y, best->y, best->y + best->h - 1);
}

DisplayLayout::Edges DisplayLayout::edgesAt(int32_t x, int32_t y) const
{
  if (m_displays.empty())
    return {};

  clamp(x, y);
  const auto &start = m_displays[indexAt(x, y)];
  Edges edges{start.x, start.y, start.x + start.w, start.y + start.h};

  // walk across displays that touch or overlap, until nothing extends the row/column
  for (bool grew = true; grew;) {
    grew = false;
    for (const auto &d : m_displays) {
      if (spansRow(d, y)) {
        if (d.x <= edges.right && d.x + d.w > edges.right) {
          edges.right = d.x + d.w;
          grew = true;
        }
        if (d.x + d.w >= edges.left && d.x < edges.left) {
          edges.left = d.x;
          grew = true;
        }
      }
      if (spansColumn(d, x)) {
        if (d.y <= edges.bottom && d.y + d.h > edges.bottom) {
          edges.bottom = d.y + d.h;
          grew = true;
        }
        if (d.y + d.h >= edges.top && d.y < edges.top) {
          edges.top = d.y;
          grew = true;
        }
      }
    }
  }
  return edges;
}

void DisplayLayout::toBoxEdges(const DisplayRect &box, int32_t zone, int32_t &x, int32_t &y) const
{
  if (m_displays.empty())
    return;

  const auto edges = edgesAt(x, y);
  const int32_t boxRight = box.x + box.w;
  const int32_t boxBottom = box.y + box.h;

  if (x >= edges.right - zone && edges.right < boxRight) {
    x += boxRight - edges.right;
  } else if (x < edges.left + zone && edges.left > box.x) {
    x -= edges.left - box.x;
  }
  if (y >= edges.bottom - zone && edges.bottom < boxBottom) {
    y += boxBottom - edges.bottom;
  } else if (y < edges.top + zone && edges.top > box.y) {
    y -= edges.top - box.y;
  }
}

} // namespace deskflow
