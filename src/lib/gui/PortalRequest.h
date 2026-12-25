/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QObject>
#include <QVariantMap>

#include <functional>

namespace deskflow::gui {

//! One call to the desktop portal, which asks the user where needed and answers with a signal
/*!
Lives until the answer has come.
*/
class PortalRequest : public QObject
{
  Q_OBJECT
public:
  enum Result : uint
  {
    Granted = 0,
    Cancelled = 1, //!< by the user
    Failed = 2
  };
  using Answer = std::function<void(uint result, const QVariantMap &results)>;

  //! Call \c method of the portal interface org.freedesktop.portal.\c interface
  /*!
  \c options goes after \c arguments, with the handle token added.
  */
  static void call(
      QObject *context, const QString &interface, const QString &method, const QVariantList &arguments,
      QVariantMap options, Answer answer
  );

  //! The version of a portal interface, 0 if the desktop doesn't have it
  static uint version(const QString &interface);

  //! A new token for a handle, unique in this process
  static QString newToken();

private Q_SLOTS:
  void answered(uint result, const QVariantMap &results);

private:
  explicit PortalRequest(QObject *context, Answer answer);
  void listen(const QString &path);

  Answer m_answer;
  QString m_path;
};

} // namespace deskflow::gui
