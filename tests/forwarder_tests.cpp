/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "forwarder.h"
#include "ruleworker.h"
#include <vector>
#include <memory>
#include <QtTest>
#include <QJsonArray>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtNetwork/QUdpSocket>
#include <QtNetwork/QNetworkDatagram>

class ForwarderTests : public QObject {
    Q_OBJECT
private slots:
    void configRoundTrip() {
        RuleConfig cfg; cfg.name="Example"; cfg.autoStart=true; cfg.ignoredSources={QStringLiteral("192.0.2.1"),QStringLiteral("2001:db8::/32")};
        RuleConfig copy; QString error;
        QVERIFY2(RuleConfig::fromJson(cfg.toJson(),copy,error),qPrintable(error));
        QCOMPARE(copy.toJson(),cfg.toJson());
        QVERIFY(copy.logSourceIp);
        cfg.logSourceIp=false;
        QVERIFY(RuleConfig::fromJson(cfg.toJson(),copy,error)); QVERIFY(!copy.logSourceIp);
        auto legacyLog=cfg.toJson(); legacyLog.remove("logSourceIp");
        QVERIFY(RuleConfig::fromJson(legacyLog,copy,error)); QVERIFY(copy.logSourceIp);
        legacyLog["logSourceIp"]=QStringLiteral("false");
        QVERIFY(!RuleConfig::fromJson(legacyLog,copy,error));
        cfg.listenAddress="invalid"; QVERIFY(!cfg.validate().isEmpty());
        cfg.listenAddress="127.0.0.1"; cfg.protocol="UDP"; cfg.targetHost="example.org"; QVERIFY(!cfg.validate().isEmpty());
    }
    void strictNetworkValidation() {
        RuleConfig cfg;
        for (const auto *bad : {"127.1", "127.000.0.1", "256.0.0.1", "0x7f000001", "127.0.0.1 ", "[::1]", "::g", "::1%bad", "127.0.0.1/24", "1.2.3.4\t"}) {
            cfg=RuleConfig{}; cfg.listenAddress=QString::fromLatin1(bad);
            QVERIFY2(!cfg.validate().isEmpty(),bad);
        }
        for (const auto *bad : {"http://example.org", "example.org:80", "bad_host", "-host", "host-", "host..org", "host!", "999.1.1.1", "127.1", "0x7f000001", "host\tname", " host", "[::1]"}) {
            cfg=RuleConfig{}; cfg.targetHost=QString::fromLatin1(bad);
            QVERIFY2(!cfg.validate().isEmpty(),bad);
        }
        for (const auto *good : {"localhost", "example.org.", "test-1.example.org", "192.0.2.1", "2001:db8::1", "::ffff:192.0.2.1", "xn--bcher-kva.example"}) {
            cfg=RuleConfig{}; cfg.targetHost=QString::fromLatin1(good);
            QVERIFY2(cfg.validate().isEmpty(),good);
        }
        cfg=RuleConfig{}; cfg.protocol="UDP"; cfg.targetHost="localhost";
        QVERIFY(!cfg.validate().isEmpty());
        cfg.targetHost="2001:db8::1"; QVERIFY(cfg.validate().isEmpty());
        for (const auto *bad : {"192.0.2.1/33", "::1/129", "::1/", "::1/-1", "::1%2", "1.2.3.4/2x", "1.2.3.4 ", "127.1"}) {
            QPair<QHostAddress,int> subnet;
            QVERIFY2(!RuleConfig::parseIgnoredSource(QString::fromLatin1(bad),subnet),bad);
        }
        RuleConfig copy; QString error;
        for (const auto &bad : {QJsonValue(0), QJsonValue(65536), QJsonValue(-1), QJsonValue(80.5), QJsonValue(QStringLiteral("80"))}) {
            auto json=RuleConfig{}.toJson(); json["listenPort"]=bad;
            QVERIFY(!RuleConfig::fromJson(json,copy,error));
            json=RuleConfig{}.toJson(); json["targetPort"]=bad;
            QVERIFY(!RuleConfig::fromJson(json,copy,error));
        }
        auto json=RuleConfig{}.toJson(); json["targetHost"]="host!";
        QVERIFY(!RuleConfig::fromJson(json,copy,error));
        json=RuleConfig{}.toJson(); json["ignoredSources"]=QJsonArray{QStringLiteral("::1/999")};
        QVERIFY(!RuleConfig::fromJson(json,copy,error));
        json=RuleConfig{}.toJson(); json["udpTimeout"]=3601;
        QVERIFY(!RuleConfig::fromJson(json,copy,error));
    }
    void tcpEcho() {
        QTcpServer echo, reserve;
        QVERIFY(echo.listen(QHostAddress::LocalHost,0));
        QVERIFY(reserve.listen(QHostAddress::LocalHost,0));
        RuleConfig cfg; cfg.listenPort=reserve.serverPort(); cfg.targetPort=echo.serverPort(); reserve.close();
        connect(&echo,&QTcpServer::newConnection,&echo,[&]{
            while(echo.hasPendingConnections()) {auto *s=echo.nextPendingConnection();connect(s,&QTcpSocket::readyRead,s,[s]{s->write(s->readAll());});connect(s,&QTcpSocket::disconnected,s,&QObject::deleteLater);if(s->bytesAvailable())s->write(s->readAll());}
        });
        Forwarder forwarder(cfg); QString error; QVERIFY2(forwarder.start(error),qPrintable(error));
        QTcpSocket client; client.connectToHost(QHostAddress::LocalHost,cfg.listenPort);
        QTRY_COMPARE(client.state(),QAbstractSocket::ConnectedState);
        QTRY_COMPARE(forwarder.sessionCount(),1);
        const auto accepted=forwarder.takeSourceLogs().join(QLatin1Char('\n'));
        QVERIFY(accepted.contains(QStringLiteral("TCP ACCEPTED source=127.0.0.1:%1").arg(client.localPort())));
        const QByteArray data(512*1024,'x'); QCOMPARE(client.write(data),qint64(data.size()));
        QByteArray received;
        connect(&client,&QTcpSocket::readyRead,&client,[&]{received+=client.readAll();});
        QTRY_COMPARE(received.size(),data.size()); QCOMPARE(received,data);
        QCOMPARE(forwarder.uploaded(),quint64(data.size())); QCOMPARE(forwarder.downloaded(),quint64(data.size()));
        client.disconnectFromHost(); QTRY_COMPARE(forwarder.sessionCount(),0);
        QVERIFY(forwarder.takeSourceLogs().join(QLatin1Char('\n')).contains(QStringLiteral("TCP CLOSED source=127.0.0.1:"))); forwarder.stop(); QVERIFY(!forwarder.isRunning());
    }
    void udpTwoClients() {
        QUdpSocket echo,reserve,a,b;
        QVERIFY(echo.bind(QHostAddress(QHostAddress::LocalHost),0)); QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg;cfg.protocol="UDP";cfg.listenPort=reserve.localPort();cfg.targetPort=echo.localPort();reserve.close();
        connect(&echo,&QUdpSocket::readyRead,&echo,[&]{while(echo.hasPendingDatagrams()){auto d=echo.receiveDatagram();echo.writeDatagram(d.makeReply(d.data()));}});
        Forwarder forwarder(cfg);QString error;QVERIFY2(forwarder.start(error),qPrintable(error));
        QVERIFY(a.bind(QHostAddress(QHostAddress::LocalHost),0));QVERIFY(b.bind(QHostAddress(QHostAddress::LocalHost),0));
        QCOMPARE(a.writeDatagram("alpha",QHostAddress::LocalHost,cfg.listenPort),qint64(5));
        QCOMPARE(b.writeDatagram("beta",QHostAddress::LocalHost,cfg.listenPort),qint64(4));
        QTRY_VERIFY(a.hasPendingDatagrams()&&b.hasPendingDatagrams());QCOMPARE(a.receiveDatagram().data(),QByteArray("alpha"));QCOMPARE(b.receiveDatagram().data(),QByteArray("beta"));
        QCOMPARE(forwarder.sessionCount(),2);QCOMPARE(forwarder.uploaded(),quint64(9));QCOMPARE(forwarder.downloaded(),quint64(9));
        const auto logs=forwarder.takeSourceLogs(); QCOMPARE(logs.size(),2);
        QVERIFY(logs.join(QLatin1Char('\n')).contains(QStringLiteral("UDP NEW SESSION source=127.0.0.1:%1").arg(a.localPort())));
        QVERIFY(logs.join(QLatin1Char('\n')).contains(QStringLiteral("UDP NEW SESSION source=127.0.0.1:%1").arg(b.localPort())));
        QCOMPARE(a.writeDatagram("again",QHostAddress::LocalHost,cfg.listenPort),qint64(5));
        QTRY_VERIFY(a.hasPendingDatagrams()); QCOMPARE(a.receiveDatagram().data(),QByteArray("again"));
        QVERIFY(forwarder.takeSourceLogs().isEmpty());
    }
    void ignoreValidation() {
        RuleConfig cfg;
        cfg.ignoredSources={QStringLiteral("127.0.0.0/8"),QStringLiteral("::1"),QStringLiteral("::ffff:192.0.2.1")};
        QVERIFY(cfg.validate().isEmpty());
        QPair<QHostAddress,int> subnet;
        QVERIFY(RuleConfig::parseIgnoredSource(cfg.ignoredSources.last(),subnet));
        QCOMPARE(subnet.first,QHostAddress(QStringLiteral("192.0.2.1")));
        QCOMPARE(subnet.second,32);
        for (const auto &bad : {"host.example","192.0.2.1/33","::1/129","192.0.2.1/","192.0.2.1/-1"}) {
            cfg.ignoredSources={QString::fromLatin1(bad)};
            QVERIFY(!cfg.validate().isEmpty());
        }
        auto legacy=RuleConfig{}.toJson(); legacy.remove("ignoredSources");
        QString error; QVERIFY(RuleConfig::fromJson(legacy,cfg,error)); QVERIFY(cfg.ignoredSources.isEmpty());
    }
    void tcpIgnored() {
        QTcpServer target,reserve;
        QVERIFY(target.listen(QHostAddress::LocalHost,0));
        QVERIFY(reserve.listen(QHostAddress::LocalHost,0));
        RuleConfig cfg; cfg.listenPort=reserve.serverPort(); cfg.targetPort=target.serverPort(); reserve.close();
        cfg.ignoredSources={QStringLiteral("127.0.0.0/8")};
        Forwarder f(cfg); QString error; QVERIFY2(f.start(error),qPrintable(error));
        QTcpSocket client; client.connectToHost(QHostAddress::LocalHost,cfg.listenPort);
        QTRY_COMPARE(f.ignored(),quint64(1));
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(f.sessionCount(),0); QCOMPARE(f.uploaded(),quint64(0));
        QTest::qWait(100); QVERIFY(!target.hasPendingConnections());
        QVERIFY(f.takeSourceLogs().join(QLatin1Char('\n')).contains(QStringLiteral("TCP IGNORED source=127.0.0.1:")));
    }
    void udpIgnored() {
        QUdpSocket target,reserve,client;
        QVERIFY(target.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg; cfg.protocol="UDP"; cfg.listenPort=reserve.localPort(); cfg.targetPort=target.localPort(); reserve.close();
        cfg.ignoredSources={QStringLiteral("127.0.0.1")};
        Forwarder f(cfg); QString error; QVERIFY2(f.start(error),qPrintable(error));
        QCOMPARE(client.writeDatagram("blocked",QHostAddress::LocalHost,cfg.listenPort),qint64(7));
        QTRY_COMPARE(f.ignored(),quint64(1));
        QCOMPARE(f.sessionCount(),0); QCOMPARE(f.uploaded(),quint64(0));
        QTest::qWait(100); QVERIFY(!target.hasPendingDatagrams());
        QVERIFY(f.takeSourceLogs().join(QLatin1Char('\n')).contains(QStringLiteral("UDP IGNORED source=127.0.0.1:%1").arg(client.localPort())));
    }
    void boundedSourceLogs() {
        QUdpSocket target,reserve,client;
        QVERIFY(target.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg; cfg.protocol="UDP"; cfg.listenPort=reserve.localPort();
        cfg.targetPort=target.localPort(); cfg.ignoredSources={QStringLiteral("127.0.0.1")}; reserve.close();
        Forwarder f(cfg); QString error; QVERIFY2(f.start(error),qPrintable(error));
        for (int i=0;i<40;++i) {
            QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
            QTRY_COMPARE(f.ignored(),quint64(i+1));
        }
        const auto batch=f.takeSourceLogs(); QCOMPARE(batch.size(),33);
        QVERIFY(batch.last().contains(QStringLiteral("8 additional source events suppressed")));
        QVERIFY(f.takeSourceLogs().isEmpty());
        QCOMPARE(f.ignored(),quint64(40)); f.stop();
        cfg.logSourceIp=false;
        Forwarder silent(cfg); QVERIFY2(silent.start(error),qPrintable(error));
        QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_COMPARE(silent.ignored(),quint64(1)); QVERIFY(silent.takeSourceLogs().isEmpty());
    }
    void globalLoggingDropsBufferedEvents() {
        QUdpSocket target,reserve,client;
        QVERIFY(target.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg; cfg.protocol="UDP"; cfg.listenPort=reserve.localPort();
        cfg.targetPort=target.localPort(); cfg.ignoredSources={QStringLiteral("127.0.0.1")};
        reserve.close();
        Forwarder f(cfg); QString error; QVERIFY2(f.start(error),qPrintable(error));
        for (int i=0;i<40;++i) {
            QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
            QTRY_COMPARE(f.ignored(),quint64(i+1));
        }
        // Clear pending messages and suppression totals, without clearing counters.
        f.setLoggingEnabled(false);
        QVERIFY(f.takeSourceLogs().isEmpty());
        QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_COMPARE(f.ignored(),quint64(41));
        f.setLoggingEnabled(true);
        QVERIFY(f.takeSourceLogs().isEmpty());
        QCOMPARE(client.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_COMPARE(f.ignored(),quint64(42));
        QCOMPARE(f.takeSourceLogs().size(),1);
        QVERIFY(f.isRunning());
    }
    void workerGlobalLoggingLive() {
        QUdpSocket target,reserve,a,b,c;
        QVERIFY(target.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg; cfg.protocol="UDP"; cfg.listenPort=reserve.localPort();
        cfg.targetPort=target.localPort(); reserve.close();
        connect(&target,&QUdpSocket::readyRead,&target,[&]{
            while(target.hasPendingDatagrams()) { auto d=target.receiveDatagram(); target.writeDatagram(d.makeReply(d.data())); }
        });
        RuleWorker worker(cfg);
        QSignalSpy sources(&worker,&RuleWorker::sourceMessages);
        QSignalSpy messages(&worker,&RuleWorker::message);
        worker.setLoggingEnabled(false);
        QString error; QVERIFY2(worker.start(error),qPrintable(error));
        QCOMPARE(a.writeDatagram("a",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_VERIFY(a.hasPendingDatagrams()); QCOMPARE(a.receiveDatagram().data(),QByteArray("a"));
        QTRY_COMPARE(worker.downloaded(),quint64(1));
        QCOMPARE(sources.size(),0); QCOMPARE(messages.size(),0);
        worker.setLoggingEnabled(true);
        // Let the worker's queued toggle execute before sending the next packet.
        QTest::qWait(100);
        QCOMPARE(b.writeDatagram("b",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_VERIFY(b.hasPendingDatagrams()); QCOMPARE(b.receiveDatagram().data(),QByteArray("b"));
        QTRY_COMPARE(worker.downloaded(),quint64(2));
        QTRY_COMPARE(sources.size(),1);
        QVERIFY(sources.at(0).at(0).toStringList().join(QLatin1Char(' ')).contains(QStringLiteral("UDP NEW SESSION source=127.0.0.1:%1").arg(b.localPort())));
        worker.setLoggingEnabled(false);
        QCOMPARE(c.writeDatagram("c",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_VERIFY(c.hasPendingDatagrams()); QCOMPARE(c.receiveDatagram().data(),QByteArray("c"));
        QTRY_COMPARE(worker.downloaded(),quint64(3));
        worker.stop(); QCOMPARE(sources.size(),1); QCOMPARE(worker.uploaded(),quint64(3));
        // Global enable must not override a per-rule opt-out.
        cfg.logSourceIp=false;
        RuleWorker silent(cfg); QSignalSpy optOut(&silent,&RuleWorker::sourceMessages);
        silent.setLoggingEnabled(false); silent.setLoggingEnabled(true);
        QVERIFY2(silent.start(error),qPrintable(error));
        QCOMPARE(a.writeDatagram("x",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_VERIFY(a.hasPendingDatagrams()); a.receiveDatagram();
        QTRY_COMPARE(silent.downloaded(),quint64(1));
        silent.stop(); QCOMPARE(optOut.size(),0);
    }
    void loadSettings() {
        RuleConfig cfg, copy; QString error;
        cfg.maxSessions=8192; cfg.tcpBufferKiB=128;
        QVERIFY(RuleConfig::fromJson(cfg.toJson(),copy,error));
        QCOMPARE(copy.maxSessions,8192); QCOMPARE(copy.tcpBufferKiB,128);
        auto legacy=cfg.toJson(); legacy.remove("maxSessions"); legacy.remove("tcpBufferKiB");
        QVERIFY(RuleConfig::fromJson(legacy,copy,error));
        QCOMPARE(copy.maxSessions,4096); QCOMPARE(copy.tcpBufferKiB,64);
        for (auto bad : {QJsonValue(0), QJsonValue(16385), QJsonValue(2.5), QJsonValue(QStringLiteral("100"))}) {
            auto json=cfg.toJson(); json["maxSessions"]=bad;
            QVERIFY(!RuleConfig::fromJson(json,copy,error));
        }
        cfg.tcpBufferKiB=1025; QVERIFY(!cfg.validate().isEmpty());
    }
    void workerConcurrentTcp() {
        QTcpServer echo,reserve;
        QVERIFY(echo.listen(QHostAddress::LocalHost,0));
        QVERIFY(reserve.listen(QHostAddress::LocalHost,0));
        RuleConfig cfg; cfg.listenPort=reserve.serverPort(); cfg.targetPort=echo.serverPort(); reserve.close();
        cfg.maxSessions=128; cfg.tcpBufferKiB=16;
        connect(&echo,&QTcpServer::newConnection,&echo,[&]{
            while(echo.hasPendingConnections()) {
                auto *s=echo.nextPendingConnection();
                connect(s,&QTcpSocket::readyRead,s,[s]{s->write(s->readAll());});
                connect(s,&QTcpSocket::disconnected,s,&QObject::deleteLater);
                if(s->bytesAvailable()) s->write(s->readAll());
            }
        });
        RuleWorker worker(cfg); QString error;
        QVERIFY2(worker.start(error),qPrintable(error));
        constexpr int count=64;
        std::vector<std::unique_ptr<QTcpSocket>> clients;
        QVector<QByteArray> received(count), sent(count);
        for(int i=0;i<count;++i) {
            auto client=std::make_unique<QTcpSocket>(); auto *s=client.get();
            sent[i]=QByteArray(128*1024,char(i));
            connect(s,&QTcpSocket::connected,s,[&,s,i]{s->write(sent[i]);});
            connect(s,&QTcpSocket::readyRead,s,[&,s,i]{received[i]+=s->readAll();});
            s->connectToHost(QHostAddress::LocalHost,cfg.listenPort);
            clients.push_back(std::move(client));
        }
        auto complete=[&]{for(int i=0;i<count;++i) if(received[i].size()!=sent[i].size()) return false; return true;};
        QTRY_VERIFY_WITH_TIMEOUT(complete(),30000);
        for(int i=0;i<count;++i) QCOMPARE(received[i],sent[i]);
        QTRY_COMPARE(worker.sessionCount(),count);
        worker.stop(); QCOMPARE(worker.uploaded(),quint64(count)*128*1024); QCOMPARE(worker.downloaded(),worker.uploaded());
        QCOMPARE(worker.sessionCount(),0);
        clients.clear();
        QVERIFY2(worker.start(error),qPrintable(error)); worker.stop();
    }
    void udpSessionLimit() {
        QUdpSocket echo,reserve,a,b;
        QVERIFY(echo.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(reserve.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(a.bind(QHostAddress(QHostAddress::LocalHost),0));
        QVERIFY(b.bind(QHostAddress(QHostAddress::LocalHost),0));
        RuleConfig cfg; cfg.protocol="UDP"; cfg.maxSessions=1;
        cfg.listenPort=reserve.localPort();cfg.targetPort=echo.localPort();reserve.close();
        Forwarder f(cfg);QString error;QVERIFY2(f.start(error),qPrintable(error));
        QCOMPARE(a.writeDatagram("a",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_COMPARE(f.sessionCount(),1);
        QCOMPARE(b.writeDatagram("b",QHostAddress::LocalHost,cfg.listenPort),qint64(1));
        QTRY_COMPARE(f.dropped(),quint64(1)); QCOMPARE(f.sessionCount(),1);
        QCOMPARE(f.uploaded(),quint64(1));
        const auto logs=f.takeSourceLogs().join(QLatin1Char('\n'));
        QVERIFY(logs.contains(QStringLiteral("UDP NEW SESSION source=127.0.0.1:%1").arg(a.localPort())));
        QVERIFY(logs.contains(QStringLiteral("UDP REJECTED (session limit) source=127.0.0.1:%1").arg(b.localPort())));
    }
    void listenConflict() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost,0));RuleConfig cfg;cfg.listenPort=server.serverPort();cfg.targetPort=1;
        Forwarder f(cfg);QString error;QVERIFY(!f.start(error));QVERIFY(!error.isEmpty());QVERIFY(!f.isRunning());
    }
};
QTEST_GUILESS_MAIN(ForwarderTests)
#include "forwarder_tests.moc"
