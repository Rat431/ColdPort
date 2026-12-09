/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "ruledialog.h"
#include <QtTest>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QMessageBox>
#include <QTimer>
#include <QJsonArray>
#include <QJsonDocument>

class RuleDialogTests : public QObject {
    Q_OBJECT
private slots:
    void duplicateNameWarning() {
        RuleDialog dialog(RuleConfig{});
        dialog.setExistingRuleNames({QStringLiteral("Web Relay"), QStringLiteral("Other")});
        auto *name = dialog.findChild<QLineEdit*>("nameEdit");
        QVERIFY(name);
        for (const auto &duplicate : {QStringLiteral("Web Relay"), QStringLiteral("  web RELAY  ")}) {
            name->setText(duplicate);
            bool warned = false;
            QTimer closer;
            connect(&closer, &QTimer::timeout, &dialog, [&] {
                if (auto *message = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    warned = message->windowTitle() == QStringLiteral("Duplicate rule name");
                    message->accept();
                }
            });
            closer.start(10);
            dialog.accept();
            closer.stop();
            QVERIFY(warned);
            QCOMPARE(dialog.result(), int(QDialog::Rejected));
            QCOMPARE(name->selectedText(), duplicate);
        }
        name->setText(QStringLiteral("Unique Relay"));
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
    }
    void editingOwnName() {
        RuleConfig cfg; cfg.name = QStringLiteral("My Relay");
        RuleDialog dialog(cfg);
        // MainWindow excludes the current row from the list when editing.
        dialog.setExistingRuleNames({QStringLiteral("Another Relay")});
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
    }
    void duplicateConfigNames() {
        RuleConfig first, second, third;
        first.name = QStringLiteral("Relay");
        second.name = QStringLiteral(" relay ");
        third.name = QStringLiteral("Relay (2)");
        const auto data = QJsonDocument(QJsonObject{{"version",1},
            {"rules",QJsonArray{first.toJson(),second.toJson(),third.toJson()}}}).toJson();
        QVector<RuleConfig> rules{third}; QString error;
        QVERIFY(!RuleConfig::decodeRules(data,rules,error));
        QVERIFY(error.contains(QStringLiteral("already exists")));
        QCOMPARE(rules.size(),1); QCOMPARE(rules.first().name,third.name);
        QStringList renamed;
        QVERIFY(RuleConfig::decodeRules(data,rules,error,&renamed));
        QCOMPARE(rules.size(),3); QCOMPARE(renamed.size(),1);
        QCOMPARE(rules[0].name,first.name);
        QCOMPARE(rules[1].name,QStringLiteral("relay (3)"));
        QCOMPARE(rules[2].name,third.name);
        const auto clean = QJsonDocument(QJsonObject{{"version",1},
            {"rules",QJsonArray{rules[0].toJson(),rules[1].toJson(),rules[2].toJson()}}}).toJson();
        QVERIFY(RuleConfig::decodeRules(clean,rules,error));
    }
    void listControls() {
        RuleConfig cfg; cfg.ignoredSources={QStringLiteral("192.0.2.1")};
        RuleDialog dialog(cfg);
        auto *list=dialog.findChild<QListWidget*>("ignoredSourcesList");
        auto *entry=dialog.findChild<QLineEdit*>("ignoreEntryEdit");
        auto *add=dialog.findChild<QPushButton*>("addIgnoreButton");
        auto *remove=dialog.findChild<QPushButton*>("removeIgnoreButton");
        auto *clear=dialog.findChild<QPushButton*>("clearIgnoreButton");
        QVERIFY(list && entry && add && remove && clear);
        QCOMPARE(list->count(),1);
        entry->setText("2001:db8::/32"); add->click(); QCOMPARE(list->count(),2);
        entry->setText("192.0.2.1/32"); add->click(); QCOMPARE(list->count(),2);
        list->selectAll(); remove->click(); QCOMPARE(list->count(),0);
        entry->setText("10.0.0.0/8"); add->click(); QCOMPARE(list->count(),1);
        clear->click(); QCOMPARE(list->count(),0);
        entry->setText("::1"); dialog.accept();
        QCOMPARE(dialog.result(),int(QDialog::Accepted));
        QCOMPARE(dialog.config().ignoredSources,QStringList{QStringLiteral("::1")});
    }
    void sourceLoggingToggle() {
        RuleConfig cfg; cfg.logSourceIp=false;
        RuleDialog dialog(cfg);
        auto *check=dialog.findChild<QCheckBox*>("logSourceIpCheck");
        QVERIFY(check); QVERIFY(!check->isChecked()); QVERIFY(!dialog.config().logSourceIp);
        check->setChecked(true); QVERIFY(dialog.config().logSourceIp);
    }
    void vpnModeControls() {
        RuleConfig cfg;cfg.vpnAdapter=QStringLiteral("saved-test-adapter");cfg.listenPort=45123;
        RuleDialog dialog(cfg);
        auto *mode=dialog.findChild<QCheckBox*>("vpnModeCheck");
        auto *adapter=dialog.findChild<QComboBox*>("vpnAdapterCombo");
        auto *address=dialog.findChild<QComboBox*>("vpnAddressCombo");
        auto *automatic=dialog.findChild<QCheckBox*>("piaAutoCheck");
        auto *listen=dialog.findChild<QComboBox*>("listenCombo");
        auto *port=dialog.findChild<QLineEdit*>("listenPortEdit");
        QVERIFY(mode && adapter && address && automatic && listen && port);
        QVERIFY(mode->isChecked());QVERIFY(adapter->isEnabled());QVERIFY(address->isEnabled());
        QVERIFY(!listen->isEnabled());QVERIFY(port->isEnabled());QVERIFY(!automatic->isChecked());
        QCOMPARE(dialog.config().vpnAdapter,cfg.vpnAdapter);QCOMPARE(dialog.config().listenPort,cfg.listenPort);
        port->selectAll();QTest::keyClicks(port,"12345");QCOMPARE(dialog.config().listenPort,quint16(12345));
        QTest::keyClicks(port,"!");QCOMPARE(port->text(),QStringLiteral("12345"));
        port->setText("65536");QVERIFY(!dialog.config().validate().isEmpty());port->setText("12345");
        automatic->setChecked(true);QVERIFY(!port->isEnabled());QVERIFY(dialog.config().piaAutoPort);
        automatic->setChecked(false);QVERIFY(port->isEnabled());
        mode->setChecked(false);QVERIFY(listen->isEnabled());QVERIFY(port->isEnabled());
        QVERIFY(dialog.config().vpnAdapter.isEmpty());QVERIFY(!dialog.config().piaAutoPort);
    }
    void keyboardAndPaste() {
        RuleDialog dialog(RuleConfig{});
        auto *listen=dialog.findChild<QComboBox*>("listenCombo")->lineEdit();
        auto *target=dialog.findChild<QLineEdit*>("targetEdit");
        auto *lp=dialog.findChild<QLineEdit*>("listenPortEdit");
        auto *tp=dialog.findChild<QLineEdit*>("targetPortEdit");
        auto *timeout=dialog.findChild<QLineEdit*>("timeoutEdit");
        auto *ignore=dialog.findChild<QLineEdit*>("ignoreEntryEdit");
        QVERIFY(listen && target && lp && tp && timeout && ignore);
        auto *limit=dialog.findChild<QLineEdit*>("maxSessionsEdit");
        auto *buffer=dialog.findChild<QLineEdit*>("tcpBufferEdit");
        QVERIFY(limit && buffer);
        for(auto *edit:{listen,target,lp,tp,ignore,limit,buffer}) {
            const auto before=edit->text();
            edit->setCursorPosition(before.size()); QTest::keyClicks(edit,"!");
            QCOMPARE(edit->text(),before);
            QApplication::clipboard()->setText(QStringLiteral("bad!"));
            edit->selectAll(); edit->paste(); QCOMPARE(edit->text(),before);
        }
        limit->setText("16385"); QVERIFY(!dialog.config().validate().isEmpty());
        limit->setText("4096"); buffer->setText("15"); QVERIFY(!dialog.config().validate().isEmpty());
        buffer->setText("64");
        auto *protocol=dialog.findChild<QComboBox*>("protocolCombo");
        protocol->setCurrentText("UDP");
        const auto before=target->text(); target->selectAll(); QTest::keyClicks(target,"z"); QCOMPARE(target->text(),before);
        const auto oldTimeout=timeout->text(); QTest::keyClicks(timeout,"x"); QCOMPARE(timeout->text(),oldTimeout);
        lp->setText("65536"); QVERIFY(!dialog.config().validate().isEmpty());
        lp->setText("8080"); tp->setText("0"); QVERIFY(!dialog.config().validate().isEmpty());
        tp->setText("80"); timeout->setText("3601"); QVERIFY(!dialog.config().validate().isEmpty());
        timeout->setText("60"); target->setText("::1"); QVERIFY(dialog.config().validate().isEmpty());
    }
};
QTEST_MAIN(RuleDialogTests)
#include "ruledialog_tests.moc"
