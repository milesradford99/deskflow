/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "PortalShortcuts.h"

#include "common/PlatformInfo.h"
#include "common/Settings.h"
#include "gui/PortalRequest.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDebug>
#include <QRegularExpression>
#include <QTimer>

namespace deskflow::gui::clipboard {

//! (sa{sv}): a shortcut's id and its properties
struct PortalShortcut
{
  QString id;
  QVariantMap properties;
};

QDBusArgument &operator<<(QDBusArgument &argument, const PortalShortcut &shortcut)
{
  argument.beginStructure();
  argument << shortcut.id << shortcut.properties;
  argument.endStructure();
  return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalShortcut &shortcut)
{
  argument.beginStructure();
  argument >> shortcut.id >> shortcut.properties;
  argument.endStructure();
  return argument;
}

namespace {

const auto kInterface = QStringLiteral("GlobalShortcuts");
const auto kService = QStringLiteral("org.freedesktop.portal.Desktop");
const auto kPath = QStringLiteral("/org/freedesktop/portal/desktop");
const auto kFullInterface = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");

// A window opened while the shortcut's key is down gets the key as pressed but never its release,
// which the desktop keeps, so it repeats for ever. Wait for the release, though not much longer.
constexpr int kReleaseTimeoutMs = 600;

// Keys whose XKB names differ from Qt's portable names
const QMap<int, QString> &keyNames()
{
  static const QMap<int, QString> names = {
      {Qt::Key_Space, "space"},
      {Qt::Key_Escape, "Escape"},
      {Qt::Key_Tab, "Tab"},
      {Qt::Key_Backspace, "BackSpace"},
      {Qt::Key_Return, "Return"},
      {Qt::Key_Enter, "KP_Enter"},
      {Qt::Key_Insert, "Insert"},
      {Qt::Key_Delete, "Delete"},
      {Qt::Key_Pause, "Pause"},
      {Qt::Key_Print, "Print"},
      {Qt::Key_Home, "Home"},
      {Qt::Key_End, "End"},
      {Qt::Key_Left, "Left"},
      {Qt::Key_Up, "Up"},
      {Qt::Key_Right, "Right"},
      {Qt::Key_Down, "Down"},
      {Qt::Key_PageUp, "Page_Up"},
      {Qt::Key_PageDown, "Page_Down"},
      {Qt::Key_QuoteLeft, "grave"},
      {Qt::Key_Minus, "minus"},
      {Qt::Key_Equal, "equal"},
      {Qt::Key_BracketLeft, "bracketleft"},
      {Qt::Key_BracketRight, "bracketright"},
      {Qt::Key_Backslash, "backslash"},
      {Qt::Key_Semicolon, "semicolon"},
      {Qt::Key_Apostrophe, "apostrophe"},
      {Qt::Key_Comma, "comma"},
      {Qt::Key_Period, "period"},
      {Qt::Key_Slash, "slash"},
  };
  return names;
}

} // namespace

PortalShortcuts *PortalShortcuts::instance()
{
  static auto *s_instance = new PortalShortcuts(QCoreApplication::instance());
  return s_instance;
}

bool PortalShortcuts::isAvailable()
{
  static const bool s_available = deskflow::platform::isWayland() && PortalRequest::version(kInterface) > 0;
  return s_available;
}

PortalShortcuts::PortalShortcuts(QObject *parent) : QObject(parent), m_releaseTimer(new QTimer(this))
{
  m_releaseTimer->setSingleShot(true);
  m_releaseTimer->setInterval(kReleaseTimeoutMs);
  connect(m_releaseTimer, &QTimer::timeout, this, &PortalShortcuts::trigger);

  qDBusRegisterMetaType<PortalShortcut>();
  qDBusRegisterMetaType<QList<PortalShortcut>>();
  auto bus = QDBusConnection::sessionBus();
  bus.connect(
      kService, kPath, kFullInterface, QStringLiteral("Activated"), this,
      SLOT(onActivated(QDBusObjectPath, QString, qulonglong, QVariantMap))
  );
  bus.connect(
      kService, kPath, kFullInterface, QStringLiteral("Deactivated"), this,
      SLOT(onDeactivated(QDBusObjectPath, QString, qulonglong, QVariantMap))
  );
  bus.connect(
      kService, kPath, kFullInterface, QStringLiteral("ShortcutsChanged"), this, SLOT(onShortcutsChanged(QDBusMessage))
  );
}

void PortalShortcuts::set(const QString &name, const QString &description, const QKeySequence &sequence)
{
  if (sequence.isEmpty() || toTrigger(sequence).isEmpty()) {
    if (m_shortcuts.remove(name) == 0)
      return;
  } else {
    auto &shortcut = m_shortcuts[name];
    if (shortcut.wanted == sequence && shortcut.description == description)
      return;
    shortcut = {description, sequence, {}, false};
  }
  scheduleBind();
}

void PortalShortcuts::forgetAnswer()
{
  Settings::setValue(Settings::Gui::DeclinedShortcuts, QStringList());
  bool denied = false;
  for (auto &shortcut : m_shortcuts)
    denied |= std::exchange(shortcut.denied, false);
  if (denied) {
    m_boundIds.clear();
    scheduleBind();
  }
}

bool PortalShortcuts::isRegistered(const QString &name) const
{
  const auto it = m_shortcuts.constFind(name);
  return it != m_shortcuts.constEnd() && !it->denied;
}

QKeySequence PortalShortcuts::sequence(const QString &name) const
{
  return m_shortcuts.value(name).actual;
}

QString PortalShortcuts::toTrigger(const QKeySequence &sequence)
{
  if (sequence.isEmpty())
    return {};
  const auto key = sequence[0].key();
  const auto modifiers = sequence[0].keyboardModifiers();

  QString name;
  if ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9))
    name = QChar(char16_t(key)).toLower();
  else if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
    name = QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
  else
    name = keyNames().value(key);
  if (name.isEmpty())
    return {};

  QStringList parts;
  if (modifiers & Qt::ControlModifier)
    parts << QStringLiteral("CTRL");
  if (modifiers & Qt::AltModifier)
    parts << QStringLiteral("ALT");
  if (modifiers & Qt::ShiftModifier)
    parts << QStringLiteral("SHIFT");
  if (modifiers & Qt::MetaModifier)
    parts << QStringLiteral("LOGO");
  parts << name;
  return parts.join(u'+');
}

QKeySequence PortalShortcuts::fromDescription(const QString &description)
{
  // GNOME: "Press <Shift><Control>v". Others describe it in words, which we leave alone.
  static const QRegularExpression pattern(QStringLiteral("((?:<\\w+>)*)(\\w+)$"));
  const auto match = pattern.match(description);
  if (!match.hasMatch() || match.captured(1).isEmpty())
    return {};

  const auto modifierText = match.captured(1);
  Qt::KeyboardModifiers modifiers;
  if (modifierText.contains(QLatin1String("<Control>")) || modifierText.contains(QLatin1String("<Primary>")))
    modifiers |= Qt::ControlModifier;
  if (modifierText.contains(QLatin1String("<Shift>")))
    modifiers |= Qt::ShiftModifier;
  if (modifierText.contains(QLatin1String("<Alt>")))
    modifiers |= Qt::AltModifier;
  if (modifierText.contains(QLatin1String("<Super>")))
    modifiers |= Qt::MetaModifier;

  const auto name = match.captured(2);
  int key = keyNames().key(name, 0);
  if (key == 0) {
    const auto plain = QKeySequence(name, QKeySequence::PortableText);
    if (plain.isEmpty() || plain[0].key() == Qt::Key_unknown)
      return {};
    key = plain[0].key();
  }
  return QKeySequence(QKeyCombination(modifiers, Qt::Key(key)));
}

QString PortalShortcuts::idOf(const QString &name, const Shortcut &shortcut)
{
  return name + u' ' + toTrigger(shortcut.wanted);
}

QStringList PortalShortcuts::ids() const
{
  QStringList list;
  for (auto it = m_shortcuts.cbegin(); it != m_shortcuts.cend(); ++it)
    list << idOf(it.key(), it.value());
  return list;
}

void PortalShortcuts::scheduleBind()
{
  // several shortcuts are set one after the other at start: ask for all of them at once
  if (std::exchange(m_scheduled, true))
    return;
  QTimer::singleShot(0, this, [this] {
    m_scheduled = false;
    if (ids() == m_boundIds)
      return;
    closeSession();
    m_boundIds = ids();
    if (m_boundIds.isEmpty())
      return;
    if (Settings::value(Settings::Gui::DeclinedShortcuts).toStringList() == m_boundIds) {
      qInfo("global shortcuts: turned down before, not asking again until they are changed");
      setDenied(true);
      return;
    }
    createSession();
  });
}

void PortalShortcuts::closeSession()
{
  ++m_generation; // answers to earlier requests no longer count
  m_boundIds.clear();
  if (m_session.isEmpty())
    return;
  QDBusConnection::sessionBus().asyncCall(
      QDBusMessage::createMethodCall(
          kService, std::exchange(m_session, {}), QStringLiteral("org.freedesktop.portal.Session"),
          QStringLiteral("Close")
      )
  );
}

void PortalShortcuts::createSession()
{
  const auto generation = m_generation;
  PortalRequest::call(
      this, kInterface, QStringLiteral("CreateSession"), {},
      {{QStringLiteral("session_handle_token"), PortalRequest::newToken()}},
      [this, generation](uint result, const QVariantMap &results) {
        if (generation != m_generation)
          return;
        m_session = results.value(QStringLiteral("session_handle")).toString();
        if (result != PortalRequest::Granted || m_session.isEmpty()) {
          qWarning("global shortcuts: the desktop portal refused a session");
          setDenied(true);
          return;
        }
        bind();
      }
  );
}

void PortalShortcuts::bind()
{
  QList<PortalShortcut> list;
  for (auto it = m_shortcuts.cbegin(); it != m_shortcuts.cend(); ++it) {
    list.append(
        {idOf(it.key(), it.value()),
         {{QStringLiteral("description"), it->description},
          {QStringLiteral("preferred_trigger"), toTrigger(it->wanted)}}}
    );
  }

  const auto generation = m_generation;
  PortalRequest::call(
      this, kInterface, QStringLiteral("BindShortcuts"),
      {QVariant::fromValue(QDBusObjectPath(m_session)), QVariant::fromValue(list), QString()}, {},
      [this, generation](uint result, const QVariantMap &results) {
        if (generation != m_generation)
          return;
        if (result == PortalRequest::Granted) {
          Settings::setValue(Settings::Gui::DeclinedShortcuts, QStringList());
          readTriggers(results.value(QStringLiteral("shortcuts")));
          qInfo("global shortcuts: registered with the desktop");
          return;
        }
        if (result == PortalRequest::Cancelled)
          Settings::setValue(Settings::Gui::DeclinedShortcuts, m_boundIds);
        qWarning("global shortcuts: not allowed (%u)", result);
        setDenied(true);
      }
  );
}

void PortalShortcuts::setDenied(bool denied)
{
  for (auto &shortcut : m_shortcuts)
    shortcut.denied = denied;
  Q_EMIT changed();
}

void PortalShortcuts::readTriggers(const QVariant &shortcuts)
{
  const auto list = qdbus_cast<QList<PortalShortcut>>(shortcuts);
  for (auto it = m_shortcuts.begin(); it != m_shortcuts.end(); ++it) {
    const auto id = idOf(it.key(), it.value());
    const auto found =
        std::find_if(list.cbegin(), list.cend(), [&id](const PortalShortcut &entry) { return entry.id == id; });
    it->denied = found == list.cend();
    if (!it->denied)
      it->actual = fromDescription(found->properties.value(QStringLiteral("trigger_description")).toString());
  }
  Q_EMIT changed();
}

void PortalShortcuts::onActivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
  if (session.path() != m_session)
    return;
  m_pressedId = id;
  m_releaseTimer->start();
}

void PortalShortcuts::onDeactivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
  if (session.path() == m_session && id == m_pressedId)
    trigger();
}

void PortalShortcuts::trigger()
{
  m_releaseTimer->stop();
  const auto id = std::exchange(m_pressedId, {});
  if (id.isEmpty())
    return;
  for (auto it = m_shortcuts.cbegin(); it != m_shortcuts.cend(); ++it) {
    if (idOf(it.key(), it.value()) == id) {
      Q_EMIT activated(it.key());
      return;
    }
  }
}

void PortalShortcuts::onShortcutsChanged(const QDBusMessage &message)
{
  const auto arguments = message.arguments();
  if (arguments.size() >= 2 && arguments[0].value<QDBusObjectPath>().path() == m_session)
    readTriggers(arguments[1]);
}

} // namespace deskflow::gui::clipboard
