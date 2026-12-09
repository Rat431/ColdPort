/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "mainwindow.h"
#include <QtTest>
#include <QApplication>
#include <QAction>
#include <QAbstractButton>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QUdpSocket>

class MainWindowTests : public QObject {
    Q_OBJECT
private slots:
    void globalLoggingSetting() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,directory.path());
        QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,directory.path());
        QCoreApplication::setOrganizationName(QStringLiteral("ColdPortTests"));
        QCoreApplication::setApplicationName(QStringLiteral("GlobalLogging"));
        QSettings settings; settings.clear();
        QUdpSocket reserve; QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg; cfg.name=QStringLiteral("Logging test"); cfg.protocol="UDP";
        cfg.listenPort=reserve.localPort(); reserve.close(); cfg.autoStart=true;
        cfg.ignoredSources={QStringLiteral("127.0.0.1")};
        const QJsonArray initial{cfg.toJson()};
        settings.setValue("rulesJson",QJsonDocument(QJsonObject{{"version",1},{"rules",initial}}).toJson(QJsonDocument::Compact));
        settings.setValue("loggingEnabled",false); settings.sync();
        {
            MainWindow window; window.show();
            auto *action=window.findChild<QAction*>("actionEnableLogging");
            auto *logs=window.findChild<QPlainTextEdit*>("logEdit");
            auto *table=window.findChild<QTableWidget*>("rulesTable");
            auto *stop=window.findChild<QPushButton*>("stopAllButton");
            auto *start=window.findChild<QPushButton*>("startAllButton");
            QVERIFY(action && logs && table && stop && start);
            QVERIFY(!action->isChecked()); QVERIFY(logs->toPlainText().isEmpty());
            QTRY_COMPARE(table->item(0,5)->text(),QStringLiteral("Running"));
            QUdpSocket client;
            QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
            QTRY_COMPARE(table->item(0,9)->text(),QStringLiteral("1"));
            QVERIFY(logs->toPlainText().isEmpty());
            action->trigger(); QVERIFY(action->isChecked());
            QTest::qWait(100);
            QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
            QTRY_VERIFY(logs->toPlainText().contains(QStringLiteral("UDP IGNORED source=")));
            action->trigger(); QVERIFY(!action->isChecked());
            const auto prior=logs->toPlainText();
            stop->click(); start->click();
            QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
            QTRY_COMPARE(table->item(0,9)->text(),QStringLiteral("1"));
            QCOMPARE(logs->toPlainText(),prior);
            settings.sync(); QVERIFY(!settings.value("loggingEnabled",true).toBool());
            QCOMPARE(QJsonDocument::fromJson(settings.value("rulesJson").toByteArray()).object().value("rules").toArray(),initial);
        }
        {
            MainWindow reopened; reopened.show();
            auto *action=reopened.findChild<QAction*>("actionEnableLogging");
            auto *logs=reopened.findChild<QPlainTextEdit*>("logEdit");
            QVERIFY(action && logs); QVERIFY(!action->isChecked()); QVERIFY(logs->toPlainText().isEmpty());
            action->trigger(); QVERIFY(action->isChecked());
            settings.sync(); QVERIFY(settings.value("loggingEnabled").toBool());
        }
    }
    void clearAllRules() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, directory.path());
        QCoreApplication::setOrganizationName(QStringLiteral("ColdPortTests"));
        QCoreApplication::setApplicationName(QStringLiteral("ClearRules"));
        QSettings settings;
        settings.clear();

        QTcpServer tcpProbe;
        QUdpSocket udpProbe;
        QVERIFY(tcpProbe.listen(QHostAddress::LocalHost, 0));
        QVERIFY(udpProbe.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
        const quint16 tcpPort = tcpProbe.serverPort();
        const quint16 udpPort = udpProbe.localPort();
        tcpProbe.close();
        udpProbe.close();
        RuleConfig tcp, udp, vpn, stopped;
        tcp.name = QStringLiteral("TCP active"); tcp.listenPort = tcpPort; tcp.autoStart = true;
        udp.name = QStringLiteral("UDP active"); udp.protocol = QStringLiteral("UDP"); udp.listenPort = udpPort; udp.autoStart = true;
        vpn.name = QStringLiteral("VPN waiting"); vpn.vpnAdapter = QStringLiteral("coldport-test-nonexistent-interface"); vpn.autoStart = true;
        stopped.name = QStringLiteral("Stopped rule");
        const QJsonArray initial{tcp.toJson(), udp.toJson(), vpn.toJson(), stopped.toJson()};
        settings.setValue("rulesJson", QJsonDocument(QJsonObject{{"version",1},{"rules",initial}}).toJson(QJsonDocument::Compact));
        settings.sync();
        {
            MainWindow window;
            window.show();
            auto *table = window.findChild<QTableWidget*>("rulesTable");
            auto *clear = window.findChild<QPushButton*>("clearRulesButton");
            auto *startAll = window.findChild<QPushButton*>("startAllButton");
            auto *stopAll = window.findChild<QPushButton*>("stopAllButton");
            auto *active = window.findChild<QLabel*>("activeLabel");
            auto *logs = window.findChild<QPlainTextEdit*>("logEdit");
            QVERIFY(table && clear && startAll && stopAll && active && logs);
            QTRY_COMPARE(table->rowCount(), 4);
            QTRY_COMPARE(active->text(), QStringLiteral("2 / 4"));
            QCOMPARE(table->item(2,5)->text(), QStringLiteral("Waiting for VPN"));
            table->clearSelection();
            QVERIFY(clear->isEnabled());
            logs->appendPlainText(QStringLiteral("TEST LOG SENTINEL"));

            // Use a timer to dismiss the nested modal loop, exercising the real button.
            auto confirm = [&](QMessageBox::StandardButton choice) {
                bool shown = false;
                QTimer timer;
                connect(&timer, &QTimer::timeout, &window, [&] {
                    auto *message = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                    if (!message) return;
                    if (message->windowTitle() == QStringLiteral("Clear all rules")) {
                        shown = true;
                        message->button(choice)->click();
                    } else {
                        message->reject();
                    }
                });
                timer.start(10);
                clear->click();
                timer.stop();
                return shown;
            };
            QVERIFY(confirm(QMessageBox::No));
            QCOMPARE(table->rowCount(), 4);
            QCOMPARE(active->text(), QStringLiteral("2 / 4"));
            settings.sync();
            QCOMPARE(QJsonDocument::fromJson(settings.value("rulesJson").toByteArray()).object().value("rules").toArray(), initial);

            QVERIFY(confirm(QMessageBox::Yes));
            QCOMPARE(table->rowCount(), 0);
            QCOMPARE(active->text(), QStringLiteral("0 / 0"));
            QVERIFY(!clear->isEnabled());
            QVERIFY(!startAll->isEnabled());
            QVERIFY(!stopAll->isEnabled());
            QVERIFY(logs->toPlainText().contains(QStringLiteral("TEST LOG SENTINEL")));
            QVERIFY(logs->toPlainText().contains(QStringLiteral("Cleared all 4 rule(s).")));
            QVERIFY(tcpProbe.listen(QHostAddress::LocalHost, tcpPort));
            QVERIFY(udpProbe.bind(QHostAddress::LocalHost, udpPort, QAbstractSocket::DontShareAddress));
            settings.sync();
            const auto saved = QJsonDocument::fromJson(settings.value("rulesJson").toByteArray()).object();
            QVERIFY(saved.value("rules").isArray());
            QVERIFY(saved.value("rules").toArray().isEmpty());
            // Pass the VPN polling interval to catch accidental rule resurrection.
            QTest::qWait(1100);
            QCOMPARE(table->rowCount(), 0);
        }
        {
            MainWindow reopened;
            reopened.show();
            auto *table = reopened.findChild<QTableWidget*>("rulesTable");
            auto *clear = reopened.findChild<QPushButton*>("clearRulesButton");
            QVERIFY(table && clear);
            QTRY_COMPARE(table->rowCount(), 0);
            QTRY_VERIFY(!clear->isEnabled());
        }
    }
};
QTEST_MAIN(MainWindowTests)
#include "mainwindow_tests.moc"
