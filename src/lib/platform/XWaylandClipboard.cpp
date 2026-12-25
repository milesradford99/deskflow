/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "platform/XWaylandClipboard.h"

#include "base/Log.h"
#include "platform/XWindowsClipboard.h"
#include "platform/XWindowsUtil.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xfixes.h>

#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <poll.h>
#include <tuple>
#include <unistd.h>

using namespace std::chrono_literals;

struct XWaylandClipboard::Connection
{
  Display *display = nullptr;
  Window window = None;
  int fixesEvent = 0;
  std::unique_ptr<XWindowsClipboard> clipboard;
  bool broken = false;

  bool open()
  {
    display = XOpenDisplay(nullptr);
    if (display == nullptr)
      return false;
    // without this Xlib ends the process when the X server goes away
    XSetIOErrorExitHandler(
        display, [](Display *, void *data) { static_cast<Connection *>(data)->broken = true; }, this
    );

    int fixesError = 0;
    if (!XFixesQueryExtension(display, &fixesEvent, &fixesError))
      return false;
    window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
    XSelectInput(display, window, PropertyChangeMask);
    clipboard = std::make_unique<XWindowsClipboard>(display, window, kClipboardClipboard);
    XFixesSelectSelectionInput(
        display, window, clipboard->getSelection(),
        XFixesSetSelectionOwnerNotifyMask | XFixesSelectionWindowDestroyNotifyMask |
            XFixesSelectionClientCloseNotifyMask
    );
    XFlush(display);
    return !broken;
  }

  ~Connection()
  {
    if (display == nullptr)
      return;
    // a requestor may be gone already
    XWindowsUtil::ErrorLock lock(display);
    clipboard.reset();
    // closing a broken connection would touch the dead socket again: only the descriptor is left
    if (broken)
      ::close(ConnectionNumber(display));
    else
      XCloseDisplay(display);
  }
};

XWaylandClipboard::XWaylandClipboard(std::function<void()> onChanged) : m_onChanged(std::move(onChanged))
{
  XInitThreads();
  if (pipe2(m_wakePipe, O_CLOEXEC | O_NONBLOCK) != 0) {
    LOG_ERR("clipboard: can't create a pipe");
    return;
  }
  std::promise<bool> ready;
  auto available = ready.get_future();
  m_thread = std::thread([this, promise = std::move(ready)]() mutable { run(std::move(promise)); });
  m_available = available.get();
}

XWaylandClipboard::~XWaylandClipboard()
{
  {
    std::scoped_lock lock{m_mutex};
    m_stop = true;
  }
  m_stopped.notify_all();
  wake();
  if (m_thread.joinable())
    m_thread.join();
  for (const int fd : m_wakePipe) {
    if (fd >= 0)
      ::close(fd);
  }
}

bool XWaylandClipboard::get(IClipboard *clipboard)
{
  return runTask([clipboard](Connection &connection) {
    const auto time = XWindowsUtil::getCurrentTime(connection.display, connection.window);
    return IClipboard::copy(clipboard, connection.clipboard.get(), static_cast<IClipboard::Time>(time));
  });
}

bool XWaylandClipboard::set(const IClipboard *clipboard)
{
  return runTask([clipboard](Connection &connection) {
    const auto time =
        static_cast<IClipboard::Time>(XWindowsUtil::getCurrentTime(connection.display, connection.window));
    if (clipboard != nullptr)
      return IClipboard::copy(connection.clipboard.get(), clipboard, time);
    if (!connection.clipboard->open(time))
      return false;
    const bool emptied = connection.clipboard->empty();
    connection.clipboard->close();
    return emptied;
  });
}

bool XWaylandClipboard::runTask(std::function<bool(Connection &)> function)
{
  std::future<bool> result;
  {
    std::scoped_lock lock{m_mutex};
    if (!m_connected || m_stop)
      return false;
    Task task(std::move(function));
    result = task.get_future();
    m_tasks.push_back(std::move(task));
  }
  wake();
  try {
    return result.get();
  } catch (const std::future_error &) {
    return false; // the connection went away before its turn
  }
}

void XWaylandClipboard::wake() const
{
  const char byte = 0;
  std::ignore = ::write(m_wakePipe[1], &byte, 1);
}

bool XWaylandClipboard::isStopping()
{
  std::scoped_lock lock{m_mutex};
  return m_stop;
}

void XWaylandClipboard::run(std::promise<bool> ready)
{
  bool first = true;
  while (!isStopping()) {
    Connection connection;
    const bool opened = connection.open();
    if (opened) {
      std::scoped_lock lock{m_mutex};
      m_connected = true;
    }
    if (first) {
      first = false;
      ready.set_value(opened);
      if (!opened)
        return;
      LOG_INFO("clipboard: using the desktop's clipboard through Xwayland");
    }
    if (opened)
      serve(connection);

    std::deque<Task> dropped;
    std::unique_lock lock{m_mutex};
    m_connected = false;
    dropped.swap(m_tasks);
    if (!m_stop) {
      LOG_DEBUG("clipboard: no connection to Xwayland, trying again");
      m_stopped.wait_for(lock, 2s, [this] { return m_stop; });
    }
  }
}

void XWaylandClipboard::serve(Connection &connection)
{
  // apps asking for our clipboard may vanish half way; that must not end the process
  XWindowsUtil::ErrorLock errors(connection.display);
  auto *display = connection.display;
  auto &clipboard = *connection.clipboard;

  while (!connection.broken) {
    while (!connection.broken && XPending(display) > 0) {
      XEvent event;
      XNextEvent(display, &event);
      // SelectionClear is left alone: it also comes when we take the clipboard from ourselves
      if (event.type == connection.fixesEvent + XFixesSelectionNotify) {
        const auto &change = reinterpret_cast<const XFixesSelectionNotifyEvent &>(event);
        if (change.selection == clipboard.getSelection() && change.owner != connection.window) {
          clipboard.lost(change.selection_timestamp);
          if (change.owner != None)
            m_onChanged();
        }
        continue;
      }
      switch (event.type) {
      case SelectionRequest: {
        const auto &request = event.xselectionrequest;
        clipboard.addRequest(request.owner, request.requestor, request.target, request.time, request.property);
        break;
      }
      case PropertyNotify:
        if (event.xproperty.state == PropertyDelete)
          clipboard.processRequest(event.xproperty.window, event.xproperty.time, event.xproperty.atom);
        break;
      case DestroyNotify:
        clipboard.destroyRequest(event.xdestroywindow.window);
        break;
      default:
        break;
      }
    }

    std::deque<Task> tasks;
    {
      std::scoped_lock lock{m_mutex};
      if (m_stop)
        return;
      tasks.swap(m_tasks);
    }
    if (!tasks.empty()) {
      for (auto &task : tasks) {
        if (connection.broken)
          break; // the futures of the rest report it
        task(connection);
      }
      XFlush(display);
      continue; // reading may have queued events
    }

    XFlush(display);
    pollfd fds[] = {{ConnectionNumber(display), POLLIN, 0}, {m_wakePipe[0], POLLIN, 0}};
    if (poll(fds, 2, -1) < 0 && errno != EINTR)
      return;
    if (fds[1].revents != 0) {
      char buffer[64];
      while (::read(m_wakePipe[0], buffer, sizeof(buffer)) > 0)
        ;
    }
  }
}
