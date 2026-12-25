/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "remoteview/ScreenCapturer.h"

namespace deskflow::remote {

//! Captures a Wayland session through the desktop's screen cast portal and PipeWire
std::unique_ptr<ScreenCapturer> createWaylandScreenCapturer();

} // namespace deskflow::remote
