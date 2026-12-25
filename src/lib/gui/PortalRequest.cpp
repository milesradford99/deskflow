/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "PortalRequest.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDebug>

namespace deskflow::gui {

namespace {
const auto kService = QStringLiteral("org.freedesktop.portal.Desktop");
const auto kPath = QStringLiteral("/org/freedesktop/portal/desktop");
const auto kInterfacePrefix = QStringLiteral("org.freedesktop.portal.");
const auto kRequest = QStringLiteral("org.freedesktop.portal.Request");
const auto kResponse = QStringLiteral("Response");
constexpr int kVersionTimeoutMs = 3000;
} // namespace

PortalRequest::PortalRequest(QObject *context, Answer answer) : QObject(context), m_answer(std::move(answer))
{
}

void PortalRequest::call(
    QObject *context, const QString &interface, const QString &method, const QVariantList &arguments,
    QVariantMap options, Answer answer
)
{
  auto bus = QDBusConnection::sessionBus();
  auto *request = new PortalRequest(context, std::move(answer));

  // listen before calling: the answer may come first
  const auto token = newToken();
  options[QStringLiteral("handle_token")] = token;
  const auto sender = bus.baseService().mid(1).replace(u'.', u'_');
  request->listen(QStringLiteral("%1/request/%2/%3").arg(kPath, sender, token));

  auto message = QDBusMessage::createMethodCall(kService, kPath, kInterfacePrefix + interface, method);
  message.setArguments(QVariantList(arguments) << options);
  auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), request);
  connect(watcher, &QDBusPendingCallWatcher::finished, request, [request, method](QDBusPendingCallWatcher *call) {
    const QDBusPendingReply<QDBusObjectPath> reply = *call;
    call->deleteLater();
    if (reply.isError()) {
      qWarning().noquote() << "desktop portal:" << method << "failed:" << reply.error().message();
      request->answered(Failed, {});
    } else if (reply.value().path() != request->m_path) {
      request->listen(reply.value().path()); // portals older than 0.9 choose their own path
    }
  });
}

uint PortalRequest::version(const QString &interface)
{
  auto message = QDBusMessage::createMethodCall(
      kService, kPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get")
  );
  message << (kInterfacePrefix + interface) << QStringLiteral("version");
  const QDBusReply<QDBusVariant> reply = QDBusConnection::sessionBus().call(message, QDBus::Block, kVersionTimeoutMs);
  return reply.isValid() ? reply.value().variant().toUInt() : 0;
}

QString PortalRequest::newToken()
{
  static uint s_next = 0;
  return QStringLiteral("deskflow%1").arg(++s_next);
}

void PortalRequest::listen(const QString &path)
{
  auto bus = QDBusConnection::sessionBus();
  if (!m_path.isEmpty())
    bus.disconnect(kService, m_path, kRequest, kResponse, this, SLOT(answered(uint, QVariantMap)));
  m_path = path;
  bus.connect(kService, m_path, kRequest, kResponse, this, SLOT(answered(uint, QVariantMap)));
}

void PortalRequest::answered(uint result, const QVariantMap &results)
{
  if (!m_answer)
    return;
  const auto answer = std::exchange(m_answer, nullptr);
  deleteLater();
  answer(result, results);
}

} // namespace deskflow::gui
