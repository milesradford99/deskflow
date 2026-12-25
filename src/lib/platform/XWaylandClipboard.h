/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/IClipboard.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>

//! The desktop's clipboard in a Wayland session, by way of Xwayland
/*!
Wayland only lets the focused window use the clipboard, which a background process never is.
Compositors keep the clipboard of X11 apps in step with the Wayland one, though, and X11 has no
such rule, so an X11 connection of our own reads, watches and sets it, with every format the X11
backend knows (text, HTML, images, files).

All X calls happen on a thread of its own; the public methods may be called from any other thread
and wait for it. If Xwayland goes away the thread connects again when it is back.
*/
class XWaylandClipboard
{
public:
  //! \c onChanged is called on the clipboard's thread when another app sets the clipboard
  explicit XWaylandClipboard(std::function<void()> onChanged);
  ~XWaylandClipboard();
  XWaylandClipboard(const XWaylandClipboard &) = delete;
  XWaylandClipboard &operator=(const XWaylandClipboard &) = delete;

  //! False when there is no Xwayland to use
  bool isAvailable() const
  {
    return m_available;
  }

  //! Copy the desktop's clipboard to \c clipboard
  bool get(IClipboard *clipboard);

  //! Put \c clipboard on the desktop's clipboard; null empties it
  bool set(const IClipboard *clipboard);

private:
  struct Connection;
  using Task = std::packaged_task<bool(Connection &)>;

  bool runTask(std::function<bool(Connection &)> function);
  void run(std::promise<bool> ready);
  void serve(Connection &connection);
  void wake() const;
  bool isStopping();

  std::function<void()> m_onChanged;
  bool m_available = false;
  int m_wakePipe[2] = {-1, -1};
  std::mutex m_mutex;
  std::condition_variable m_stopped;
  std::deque<Task> m_tasks;
  bool m_connected = false;
  bool m_stop = false;
  std::thread m_thread;
};
