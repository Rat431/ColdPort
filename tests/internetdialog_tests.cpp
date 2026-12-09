/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "internetdialog.h"
#include <QtTest>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QApplication>
#include <QClipboard>
#include <QSettings>
#include <QTemporaryDir>

class InternetDialogTests : public QObject {
    Q_OBJECT
private slots:
    void inputAndLoopback() {
        QTemporaryDir tmp; QVERIFY(tmp.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
        QCoreApplication::setOrganizationName("QPFTests");
        QCoreApplication::setApplicationName("InternetDialogTests");
        RuleConfig cfg; cfg.listenAddress="127.0.0.1"; cfg.listenPort=8080;
        InternetDialog dialog(cfg,true);
        auto *port=dialog.findChild<QLineEdit*>("externalPortEdit");
        auto *map=dialog.findChild<QPushButton*>("mapButton");
        auto *check=dialog.findChild<QPushButton*>("checkButton");
        auto *remove=dialog.findChild<QPushButton*>("unmapButton");
        auto *ip=dialog.findChild<QComboBox*>("localIpCombo");
        QVERIFY(port&&map&&check&&remove&&ip);
        QVERIFY(!ip->isEditable());
        QCOMPARE(port->text(),QStringLiteral("8080"));
        port->selectAll(); QTest::keyClicks(port,"!"); QCOMPARE(port->text(),QStringLiteral("8080"));
        QApplication::clipboard()->setText("80x"); port->selectAll(); port->paste(); QCOMPARE(port->text(),QStringLiteral("8080"));
        QVERIFY(!map->isEnabled()); // Loopback can never receive router traffic.
        for (const QString &invalid: {QStringLiteral("0"),QStringLiteral("65536"),QStringLiteral("+80"),QStringLiteral("80x"),QString()}) {
            port->setText(invalid); QVERIFY(!map->isEnabled()); QVERIFY(!check->isEnabled()); QVERIFY(!remove->isEnabled());
        }
        port->setText("65535"); QVERIFY(!map->isEnabled());
        cfg.listenAddress="0.0.0.0";
        InternetDialog stopped(cfg,false);
        QVERIFY(!stopped.findChild<QPushButton*>("mapButton")->isEnabled());
    }
};
QTEST_MAIN(InternetDialogTests)
#include "internetdialog_tests.moc"
