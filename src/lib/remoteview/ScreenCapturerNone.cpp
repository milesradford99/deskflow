/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

// Builds without X11: Wayland only, or no capture at all and the viewer says so.

#include "remoteview/ScreenCapturer.h"
#if HAVE_PIPEWIRE
#include "common/PlatformInfo.h"
#include "remoteview/ScreenCapturerWayland.h"
#endif

namespace deskflow::remote {

std::unique_ptr<ScreenCapturer> createScreenCapturer(const QString &)
{
#if HAVE_PIPEWIRE
  if (deskflow::platform::isWayland())
    return createWaylandScreenCapturer();
#endif
  return nullptr;
}

} // namespace deskflow::remote
