/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#import "OSXHelpers.h"
#include <QGuiApplication>
#include <QWidget>

#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <CoreData/CoreData.h>
#import <Foundation/Foundation.h>
#import <UserNotifications/UNNotification.h>
#import <UserNotifications/UNNotificationContent.h>
#import <UserNotifications/UNNotificationTrigger.h>
#import <UserNotifications/UNUserNotificationCenter.h>
#import <objc/runtime.h>

#import <QtGlobal>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace {
std::function<void(bool, const QString &)> s_copyShortcutPressed;
id s_copyGlobalMonitor = nil;
id s_copyLocalMonitor = nil;
std::function<bool(bool)> s_shouldQuit;
IMP s_originalShouldTerminate = nullptr;
BOOL s_isSystemShuttingDown = NO;
} // namespace

void requestOSXNotificationPermission()
{
#if OSX_DEPLOYMENT_TARGET >= 1014
  if (isOSXDevelopmentBuild()) {
    qWarning("Not requesting notification permission in dev build");
    return;
  }

  UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
  [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert + UNAuthorizationOptionSound)
                        completionHandler:^(BOOL granted, NSError *_Nullable error) {
                          if (error != nil) {
                            qWarning(
                                "Notification permission request error: %s",
                                [[NSString stringWithFormat:@"%@", error] UTF8String]
                            );
                          }
                        }];
#endif
}

bool isOSXDevelopmentBuild()
{
  std::string bundleURL = [[[NSBundle mainBundle] bundleURL].absoluteString UTF8String];
  return (bundleURL.find("Applications/Deskflow.app") == std::string::npos);
}

bool showOSXNotification(const QString &title, const QString &body)
{
#if OSX_DEPLOYMENT_TARGET >= 1014
  // accessing notification center on unsigned build causes an immidiate
  // application shutodown (in this case, server) and cannot be caught
  // to avoid issues with it need to first check if this is a dev build
  if (isOSXDevelopmentBuild()) {
    qWarning("Not showing notification in dev build");
    return false;
  }

  requestOSXNotificationPermission();

  UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];

  UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
  content.title = title.toNSString();
  content.body = body.toNSString();

  // Create the request object.
  UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:@"SecureInput"
                                                                        content:content
                                                                        trigger:nil];

  [center
      addNotificationRequest:request
       withCompletionHandler:^(NSError *_Nullable error) {
         if (error != nil) {
           qWarning("Notification display request error: %s", [[NSString stringWithFormat:@"%@", error] UTF8String]);
         }
       }];
#else
  NSUserNotification *notification = [[NSUserNotification alloc] init];
  notification.title = title.toNSString();
  notification.informativeText = body.toNSString();
  notification.soundName = NSUserNotificationDefaultSoundName; // Will play a default sound
  [[NSUserNotificationCenter defaultUserNotificationCenter] deliverNotification:notification];
  [notification autorelease];
#endif
  return true;
}

bool isOSXInterfaceStyleDark()
{
  // Implementation from http://stackoverflow.com/a/26472651
  NSDictionary *dict = [[NSUserDefaults standardUserDefaults] persistentDomainForName:NSGlobalDomain];
  id style = [dict objectForKey:@"AppleInterfaceStyle"];
  return (style && [style isKindOfClass:[NSString class]] && NSOrderedSame == [style caseInsensitiveCompare:@"dark"]);
}

void forceAppActive()
{
  [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
  [[NSApplication sharedApplication] setActivationPolicy:NSApplicationActivationPolicyRegular];
}

//! The NSWindow of a top level widget, nil when there is none.
static NSWindow *nsWindowOf(QWidget *window)
{
  // winId() is only an NSView on the Cocoa platform; under "offscreen" (unit tests) it isn't
  if (!window || QGuiApplication::platformName() != QLatin1String("cocoa"))
    return nil;
  auto *view = (__bridge NSView *)reinterpret_cast<void *>(window->winId());
  return view.window;
}

void macOSOrderFrontWithoutActivating(QWidget *window)
{
  if (NSWindow *nsWindow = nsWindowOf(window))
    [nsWindow orderFrontRegardless];
}

void macOSNativeHide()
{
  [NSApp hide:nil];
  [[NSApplication sharedApplication] setActivationPolicy:NSApplicationActivationPolicyAccessory];
}

//! True when the quit being handled is an Apple event from another process, except the Dock
//! (its "Quit" item is the user's own choice, like Cmd+Q).
static bool quitRequestedByAnotherApp()
{
  NSAppleEventDescriptor *event = [[NSAppleEventManager sharedAppleEventManager] currentAppleEvent];
  if (event == nil || event.eventClass != kCoreEventClass || event.eventID != kAEQuitApplication)
    return false;
  NSAppleEventDescriptor *pidDescriptor = [event attributeDescriptorForKeyword:keySenderPIDAttr];
  if (pidDescriptor == nil)
    return false;
  const pid_t pid = pidDescriptor.int32Value;
  if (pid == 0 || pid == getpid())
    return false;
  NSString *sender = [NSRunningApplication runningApplicationWithProcessIdentifier:pid].bundleIdentifier;
  qInfo("quit requested by %s (pid %d)", sender ? sender.UTF8String : "unknown", static_cast<int>(pid));
  return ![sender isEqualToString:@"com.apple.dock"];
}

static NSApplicationTerminateReply deskflow_applicationShouldTerminate(id self, SEL _cmd, NSApplication *sender)
{
  // Don't intercept a system shutdown (or logoff/restart)
  if (!s_isSystemShuttingDown && s_shouldQuit && !s_shouldQuit(quitRequestedByAnotherApp())) {
    return NSTerminateCancel;
  }

  // Execute Qt's applicationShouldTerminate
  if (s_originalShouldTerminate) {
    using ShouldTerminateFn = NSApplicationTerminateReply (*)(id, SEL, NSApplication *);
    return reinterpret_cast<ShouldTerminateFn>(s_originalShouldTerminate)(self, _cmd, sender);
  }

  return NSTerminateNow;
}

void installQuitHandler(std::function<bool(bool)> shouldQuit)
{
  s_shouldQuit = std::move(shouldQuit);

  Class cls = [[NSApp delegate] class];
  SEL selector = @selector(applicationShouldTerminate:);

  Method method = class_getInstanceMethod(cls, selector);
  if (method) {
    s_originalShouldTerminate = method_getImplementation(method);
    method_setImplementation(method, (IMP)deskflow_applicationShouldTerminate);
  } else {
    class_addMethod(cls, selector, (IMP)deskflow_applicationShouldTerminate, "l@:@");
  }

  // shutdown is also triggered for logout/restart
  [[[NSWorkspace sharedWorkspace] notificationCenter] addObserverForName:NSWorkspaceWillPowerOffNotification
                                                                  object:nil
                                                                   queue:[NSOperationQueue mainQueue]
                                                              usingBlock:^(NSNotification *note) {
                                                                Q_UNUSED(note)
                                                                s_isSystemShuttingDown = YES;
                                                              }];
}

long macPasteboardChangeCount()
{
  return static_cast<long>([[NSPasteboard generalPasteboard] changeCount]);
}

bool macPasteboardIsConcealed()
{
  // See http://nspasteboard.org for the conventions used by password managers.
  NSArray<NSPasteboardType> *types = [[NSPasteboard generalPasteboard] types];
  for (NSString *type in @[
         @"org.nspasteboard.ConcealedType", @"org.nspasteboard.TransientType", @"org.nspasteboard.AutoGeneratedType",
         @"com.agilebits.onepassword"
       ]) {
    if ([types containsObject:type])
      return true;
  }
  return false;
}

bool macScreenCaptureAllowed()
{
  return CGPreflightScreenCaptureAccess();
}

void macRequestScreenCaptureAccess()
{
  CGRequestScreenCaptureAccess();
}

static void handleCopyShortcutEvent(NSEvent *event)
{
  if (!s_copyShortcutPressed || event.type != NSEventTypeKeyDown || event.isARepeat)
    return;

  // exactly Cmd: Cmd+Shift+C and friends do other things in many apps
  const NSEventModifierFlags flags = event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask;
  const NSEventModifierFlags relevant =
      NSEventModifierFlagCommand | NSEventModifierFlagShift | NSEventModifierFlagControl | NSEventModifierFlagOption;
  if ((flags & relevant) != NSEventModifierFlagCommand)
    return;

  // the character follows the keyboard layout (Dvorak, AZERTY); the key code is a fallback
  NSString *chars = event.charactersIgnoringModifiers.lowercaseString;
  bool copy = false;
  bool cut = false;
  if (chars.length > 0) {
    copy = [chars isEqualToString:@"c"];
    cut = [chars isEqualToString:@"x"];
  } else {
    copy = event.keyCode == kVK_ANSI_C;
    cut = event.keyCode == kVK_ANSI_X;
  }
  if (!copy && !cut)
    return;

  NSRunningApplication *app = [[NSWorkspace sharedWorkspace] frontmostApplication];
  const QString name = app.localizedName ? QString::fromNSString(app.localizedName) : QString();
  s_copyShortcutPressed(cut, name);
}

void macMonitorCopyShortcuts(std::function<void(bool cut, const QString &appName)> pressed)
{
  s_copyShortcutPressed = std::move(pressed);
  if (s_copyGlobalMonitor == nil) {
    // other apps' key presses; macOS only delivers them with Accessibility access
    s_copyGlobalMonitor = [NSEvent addGlobalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                                                 handler:^(NSEvent *event) {
                                                                   handleCopyShortcutEvent(event);
                                                                 }];
    [s_copyGlobalMonitor retain]; // kept for the life of the app
  }
  if (s_copyLocalMonitor == nil) {
    // and Deskflow's own windows, which the global monitor never sees
    s_copyLocalMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                                               handler:^NSEvent *(NSEvent *event) {
                                                                 handleCopyShortcutEvent(event);
                                                                 return event;
                                                               }];
    [s_copyLocalMonitor retain];
  }
}

bool macSecureInputEnabled()
{
  return IsSecureEventInputEnabled();
}

void macMakeFloatingOverlay(QWidget *window)
{
  NSWindow *nsWindow = nsWindowOf(window);
  if (nsWindow == nil)
    return;
  nsWindow.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                                NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorStationary |
                                NSWindowCollectionBehaviorIgnoresCycle;
  nsWindow.level = NSStatusWindowLevel;
  nsWindow.hidesOnDeactivate = NO;
}
