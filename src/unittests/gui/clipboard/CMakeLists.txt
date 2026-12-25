# SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
# SPDX-License-Identifier: MIT

create_test(
  NAME ClipboardHistoryTests
  DEPENDS gui
  SOURCE ClipboardHistoryTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
)

create_test(
  NAME CopyFeedbackTests
  DEPENDS gui
  SOURCE CopyFeedbackTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
)

if(UNIX AND NOT APPLE)
  create_test(
    NAME PortalShortcutsTests
    DEPENDS gui
    SOURCE PortalShortcutsTests.cpp
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
  )
endif()
