/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "PortalShortcutsTests.h"

#include "gui/clipboard/PortalShortcuts.h"

using deskflow::gui::clipboard::PortalShortcuts;

void PortalShortcutsTests::toTrigger_data()
{
  QTest::addColumn<QKeySequence>("sequence");
  QTest::addColumn<QString>("trigger");

  QTest::newRow("letter") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_V) << "CTRL+ALT+v";
  QTest::newRow("digit") << QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_4) << "SHIFT+LOGO+4";
  QTest::newRow("function key") << QKeySequence(Qt::Key_F12) << "F12";
  QTest::newRow("empty") << QKeySequence() << "";
  QTest::newRow("no portal name") << QKeySequence(Qt::CTRL | Qt::Key_Yacute) << "";
}

void PortalShortcutsTests::toTrigger()
{
  QFETCH(QKeySequence, sequence);
  QFETCH(QString, trigger);
  QCOMPARE(PortalShortcuts::toTrigger(sequence), trigger);
}

void PortalShortcutsTests::fromDescription_data()
{
  QTest::addColumn<QString>("description");
  QTest::addColumn<QKeySequence>("sequence");

  QTest::newRow("gnome") << "Press <Shift><Control>v" << QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V);
  QTest::newRow("translated") << QStringLiteral("按下 <Alt><Super>F5") << QKeySequence(Qt::META | Qt::ALT | Qt::Key_F5);
  QTest::newRow("words only") << "Meta and V" << QKeySequence();
  QTest::newRow("empty") << "" << QKeySequence();
}

void PortalShortcutsTests::fromDescription()
{
  QFETCH(QString, description);
  QFETCH(QKeySequence, sequence);
  QCOMPARE(PortalShortcuts::fromDescription(description), sequence);
}

QTEST_MAIN(PortalShortcutsTests)
