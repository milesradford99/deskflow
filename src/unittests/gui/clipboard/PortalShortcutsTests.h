/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class PortalShortcutsTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void toTrigger_data();
  void toTrigger();
  void fromDescription_data();
  void fromDescription();
};
