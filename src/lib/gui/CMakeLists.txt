# SPDX-FileCopyrightText: (C) 2024 - 2026 Deskflow Developers
# SPDX-FileCopyrightText: (C) 2024 Symless Ltd
# SPDX-License-Identifier: MIT

set(target gui)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(APPLE)
  set (platform_sources
    OSXHelpers.h
    OSXHelpers.mm
    permissions/PermissionsMac.mm
  )
else()
  set (platform_sources
    permissions/PermissionsStub.cpp
  )
endif()

add_library(${target} STATIC
  ${platform_sources}
  ComputerSetupModel.cpp
  ComputerSetupModel.h
  Diagnostic.cpp
  Diagnostic.h
  FileTail.cpp
  FileTail.h
  Logger.cpp
  Logger.h
  MainWindow.cpp
  MainWindow.h
  MainWindowUi.cpp
  MainWindowUi.h
  Messages.cpp
  Messages.h
  StyleUtils.h
  Theme.cpp
  pages/ClipboardPage.cpp
  pages/ClipboardPage.h
  pages/OverlayPage.cpp
  pages/OverlayPage.h
  pages/PermissionsPage.cpp
  pages/PermissionsPage.h
  permissions/Permissions.cpp
  permissions/Permissions.h
  pages/RebuildablePage.cpp
  pages/RebuildablePage.h
  pages/RemotePage.cpp
  pages/RemotePage.h
  pages/ScreenshotPage.cpp
  pages/ScreenshotPage.h
  pages/SettingsPage.cpp
  pages/SettingsPage.h
  Theme.h
  TlsUtility.cpp
  TlsUtility.h
  VersionChecker.cpp
  VersionChecker.h
  clipboard/ClipboardHistory.cpp
  clipboard/ClipboardHistory.h
  clipboard/ClipboardHistoryDelegate.cpp
  clipboard/ClipboardHistoryDelegate.h
  clipboard/ClipboardHistoryFilterModel.cpp
  clipboard/ClipboardHistoryFilterModel.h
  clipboard/ClipboardHistoryItem.cpp
  clipboard/ClipboardHistoryItem.h
  clipboard/ClipboardHistoryModel.cpp
  clipboard/ClipboardHistoryModel.h
  clipboard/ClipboardHistoryPopup.cpp
  clipboard/ClipboardHistoryPopup.h
  clipboard/ClipboardMonitor.cpp
  clipboard/ClipboardMonitor.h
  clipboard/CopyFeedback.cpp
  clipboard/CopyFeedback.h
  clipboard/GlobalHotkey.cpp
  clipboard/GlobalHotkey.h
  clipboard/ShortcutDialog.cpp
  clipboard/ShortcutDialog.h
  screenshot/Annotation.cpp
  screenshot/Annotation.h
  screenshot/AnnotationCanvas.cpp
  screenshot/AnnotationCanvas.h
  screenshot/RegionSelector.cpp
  screenshot/RegionSelector.h
  screenshot/ScreenshotEditor.cpp
  screenshot/ScreenshotEditor.h
  screenshot/ScreenshotThumbnail.cpp
  screenshot/ScreenshotThumbnail.h
  remote/RemoteViewManager.cpp
  remote/RemoteViewManager.h
  remote/RemoteViewWindow.cpp
  remote/RemoteViewWindow.h
  screenshot/ScreenshotTool.cpp
  screenshot/ScreenshotTool.h
  config/ComputerConfig.h
  config/Computer.cpp
  config/Computer.h
  config/ComputerList.cpp
  config/ComputerList.h
  config/ServerConfig.cpp
  config/ServerConfig.h
  core/CoreProcess.cpp
  core/CoreProcess.h
  core/NetworkMonitor.cpp
  core/NetworkMonitor.h
  dialogs/AboutDialog.cpp
  dialogs/AboutDialog.h
  dialogs/AboutDialog.ui
  dialogs/ActionDialog.cpp
  dialogs/ActionDialog.h
  dialogs/ActionDialog.ui
  dialogs/ClientConfigDialog.h
  dialogs/ClientConfigDialog.cpp
  dialogs/ClientConfigDialog.ui
  dialogs/ComputerSettingsDialog.cpp
  dialogs/ComputerSettingsDialog.h
  dialogs/ComputerSettingsDialog.ui
  dialogs/FingerprintDialog.cpp
  dialogs/FingerprintDialog.h
  dialogs/HelpDialog.cpp
  dialogs/HelpDialog.h
  dialogs/HotkeyDialog.cpp
  dialogs/HotkeyDialog.h
  dialogs/HotkeyDialog.ui
  dialogs/ServerConfigDialog.cpp
  dialogs/ServerConfigDialog.h
  dialogs/ServerConfigDialog.ui
  ipc/IpcClient.cpp
  ipc/IpcClient.h
  ipc/DaemonIpcClient.cpp
  ipc/DaemonIpcClient.h
  ipc/CoreIpcClient.cpp
  ipc/CoreIpcClient.h
  validators/AliasValidator.cpp
  validators/AliasValidator.h
  validators/ComputerDuplicationsValidator.cpp
  validators/ComputerDuplicationsValidator.h
  validators/ComputerLineNameValidator.cpp
  validators/ComputerLineNameValidator.h
  validators/ComputerNameValidator.cpp
  validators/ComputerNameValidator.h
  validators/EmptyStringValidator.cpp
  validators/EmptyStringValidator.h
  validators/IStringValidator.cpp
  validators/IStringValidator.h
  validators/LineEditValidator.cpp
  validators/LineEditValidator.h
  validators/SpacesValidator.cpp
  validators/SpacesValidator.h
  validators/ValidationError.cpp
  validators/ValidationError.h
  validators/IpAddressValidator.cpp
  validators/IpAddressValidator.h
  widgets/ActivityOverlay.cpp
  widgets/ActivityOverlay.h
  widgets/CopyToast.cpp
  widgets/CopyToast.h
  widgets/CursorLocator.cpp
  widgets/CursorLocator.h
  widgets/ComputerSetupView.cpp
  widgets/ComputerSetupView.h
  widgets/FileTransferWidget.cpp
  widgets/FileTransferWidget.h
  widgets/FingerprintPreview.cpp
  widgets/FingerprintPreview.h
  widgets/KeySequenceWidget.cpp
  widgets/KeySequenceWidget.h
  widgets/LogView.cpp
  widgets/LogView.h
  widgets/MacControls.cpp
  widgets/MacControls.h
  widgets/LogWidget.h
  widgets/LogWidget.cpp
  widgets/NewComputerWidget.cpp
  widgets/NewComputerWidget.h
  widgets/RemoveComputerWidget.cpp
  widgets/RemoveComputerWidget.h
  widgets/SearchWidget.h
  widgets/SearchWidget.cpp
  widgets/StatusBar.cpp
  widgets/StatusBar.h
  widgets/SettingsDialogButtonBox.cpp
  widgets/SettingsDialogButtonBox.h
)

target_link_libraries(${target}
  PUBLIC
    common
    platform
    net
    remoteview
    Qt6::Widgets
)

# Wayland leaves global shortcuts and screenshots to the desktop portal
if(UNIX AND NOT APPLE)
  target_sources(${target} PRIVATE
    PortalRequest.cpp
    PortalRequest.h
    clipboard/PortalShortcuts.cpp
    clipboard/PortalShortcuts.h
  )
  target_link_libraries(${target} PRIVATE Qt6::DBus)
  target_compile_definitions(${target} PRIVATE DESKFLOW_PORTAL=1)
endif()

if(APPLE)
  target_link_libraries(${target} PRIVATE "-framework Security" "-framework ApplicationServices" "-framework CoreGraphics" "-framework Carbon")
endif()
