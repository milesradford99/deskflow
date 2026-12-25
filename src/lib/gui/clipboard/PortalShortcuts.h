/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <QVariantMap>

class QTimer;

namespace deskflow::gui::clipboard {

//! The app's global shortcuts on Wayland, registered with the desktop portal
/*!
The desktop shows the user the shortcuts once, to allow or change them, and remembers the answer
by shortcut id. It keeps one list for the app and replaces it with each registration, so all
shortcuts are registered together. It also ignores a new key for an id it knows; the key is part
of our ids for that reason, and choosing another one in the app asks again.
*/
class PortalShortcuts : public QObject
{
  Q_OBJECT
public:
  static PortalShortcuts *instance();

  //! True in a Wayland session whose desktop offers global shortcuts
  static bool isAvailable();

  //! Set the shortcut called \c name; an empty \c sequence removes it
  void set(const QString &name, const QString &description, const QKeySequence &sequence);

  //! Ask the user again even if they turned these shortcuts down; call before set()
  void forgetAnswer();

  //! False once the user or the desktop has turned the shortcut down
  bool isRegistered(const QString &name) const;

  //! The keys the desktop uses, which the user may have changed; empty if unknown
  QKeySequence sequence(const QString &name) const;

  //! A key sequence in the notation of the portal ("CTRL+SHIFT+v"); empty if it has none
  static QString toTrigger(const QKeySequence &sequence);
  //! The key sequence in the portal's description of a trigger ("Press <Shift><Control>v")
  static QKeySequence fromDescription(const QString &description);

Q_SIGNALS:
  void activated(const QString &name);
  void changed();

private Q_SLOTS:
  void onActivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
  void
  onDeactivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
  void onShortcutsChanged(const QDBusMessage &message);

private:
  struct Shortcut
  {
    QString description;
    QKeySequence wanted;
    QKeySequence actual;
    bool denied = false;
  };

  explicit PortalShortcuts(QObject *parent);
  static QString idOf(const QString &name, const Shortcut &shortcut);
  QStringList ids() const;
  void scheduleBind();
  void createSession();
  void bind();
  void closeSession();
  void setDenied(bool denied);
  void readTriggers(const QVariant &shortcuts);
  void trigger();

  QMap<QString, Shortcut> m_shortcuts;
  QStringList m_boundIds;
  QString m_session;
  uint m_generation = 0;
  bool m_scheduled = false;
  QString m_pressedId;
  QTimer *m_releaseTimer;
};

} // namespace deskflow::gui::clipboard
