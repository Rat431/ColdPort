/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "piamonitor.h"
#include "vpnadapter.h"
#include "ruleconfig.h"
#include "forwarder.h"
#include <QtTest>

class PiaMonitorTests : public QObject {
    Q_OBJECT
private slots:
    void assignedPort() {
        QCOMPARE(PiaMonitor::parsePort(QStringLiteral("1")),quint16(1));
        QCOMPARE(PiaMonitor::parsePort(QStringLiteral(" 45123\r\n")),quint16(45123));
        QCOMPARE(PiaMonitor::parsePort(QStringLiteral("65535")),quint16(65535));
        for(const auto *bad:{"0","65536","-1","+123","80.0","1 2","123\n456","Inactive","Attempting","Failed","Unavailable","Unknown","80!",""})
            QCOMPARE(PiaMonitor::parsePort(QString::fromLatin1(bad)),quint16(0));
    }
    void missingAdapter() {
        QVERIFY(PiaMonitor::adapterAddress(QString()).isEmpty());
        QVERIFY(PiaMonitor::adapterAddress(QStringLiteral("no-such-adapter-3b73df93-f239-4f37-9452-d7c2d576b173")).isEmpty());
    }
    void configRoundTrip() {
        RuleConfig cfg;cfg.vpnAdapter=QStringLiteral("saved-adapter");cfg.listenPort=45123;cfg.vpnAddress=QStringLiteral("10.8.0.2");
        RuleConfig loaded;QString error;
        QVERIFY2(RuleConfig::fromJson(cfg.toJson(),loaded,error),qPrintable(error));
        QCOMPARE(loaded.vpnAdapter,cfg.vpnAdapter);QCOMPARE(loaded.listenPort,cfg.listenPort);QCOMPARE(loaded.vpnAddress,cfg.vpnAddress);QVERIFY(!loaded.piaAutoPort);
        auto legacy=cfg.toJson();legacy.remove("vpnAdapter");legacy.remove("vpnAddress");legacy.remove("piaAutoPort");
        QVERIFY(RuleConfig::fromJson(legacy,loaded,error));QVERIFY(loaded.vpnAdapter.isEmpty());
        legacy["piaAdapter"]=cfg.vpnAdapter;QVERIFY(RuleConfig::fromJson(legacy,loaded,error));QVERIFY(loaded.piaAutoPort);QCOMPARE(loaded.vpnAdapter,cfg.vpnAdapter);
        legacy["piaAdapter"]=true;QVERIFY(!RuleConfig::fromJson(legacy,loaded,error));
        cfg.vpnAdapter=QStringLiteral("bad\nname");QVERIFY(!cfg.validate().isEmpty());
    }
    void genericValidation() {
        RuleConfig cfg;cfg.vpnAdapter=QStringLiteral("saved-adapter");cfg.listenPort=65535;
        QVERIFY(cfg.validate().isEmpty());
        cfg.listenPort=0;QVERIFY(!cfg.validate().isEmpty());cfg.listenPort=12345;
        cfg.vpnAddress=QStringLiteral("2001:db8::1");QVERIFY(cfg.validate().isEmpty());
        cfg.piaAutoPort=true;QVERIFY(!cfg.validate().isEmpty());cfg.piaAutoPort=false;
        for(const auto *bad:{"0.0.0.0","::","127.0.0.1","fe80::1","bad!","10.8.0.999"}){cfg.vpnAddress=QString::fromLatin1(bad);QVERIFY(!cfg.validate().isEmpty());}
        QVERIFY(VpnAdapter::resolve(cfg.vpnAdapter).isEmpty());
        QVERIFY(VpnAdapter::resolve(QString()).isEmpty());
        QVERIFY(VpnAdapter::resolve(cfg.vpnAdapter,QStringLiteral("10.8.0.2")).isEmpty());
        for(const auto &iface:QNetworkInterface::allInterfaces()){
            if(iface.flags().testFlag(QNetworkInterface::IsLoopBack))QVERIFY(VpnAdapter::addresses(iface).isEmpty());
            for(const auto &ip:VpnAdapter::addresses(iface))QCOMPARE(VpnAdapter::resolve(iface.name(),ip),ip);
        }
        auto obj=cfg.toJson();obj["vpnAdapter"]=123;RuleConfig loaded;QString error;QVERIFY(!RuleConfig::fromJson(obj,loaded,error));
    }
    void noUnresolvedBind() {
        RuleConfig cfg;cfg.vpnAdapter=QStringLiteral("saved-adapter");
        Forwarder f(cfg);QString error;
        QVERIFY(!f.start(error));QVERIFY(error.contains(QStringLiteral("VPN")));
    }
};
QTEST_GUILESS_MAIN(PiaMonitorTests)
#include "piamonitor_tests.moc"
