/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include "ruleconfig.h"
#include <QObject>
#include <QtNetwork/QHostAddress>
#include <QVector>
#include <QHash>
#include <QSet>
#include <QElapsedTimer>
#include <QTimer>
class QTcpServer;
class QTcpSocket;
class QUdpSocket;
class TcpSession;

class Forwarder : public QObject {
    Q_OBJECT
public:
    explicit Forwarder(RuleConfig config, QObject *parent = nullptr);
    ~Forwarder() override;
    bool start(QString &error);
    void stop();
    bool isRunning() const { return tcp_ || udp_; }
    quint64 uploaded() const { return up_; }
    quint64 downloaded() const { return down_; }
    quint64 ignored() const { return ignored_; }
    quint64 dropped() const { return dropped_; }
    int sessionCount() const { return sessions_.size() + peers_.size(); }
    // Worker-thread only: drain bounded diagnostics once per stats interval.
    QStringList takeSourceLogs();
    // Worker-thread only; does not change the per-rule source logging preference.
    void setLoggingEnabled(bool enabled);
signals:
    void message(const QString &text);
private:
    bool isIgnored(const QHostAddress &source);
    bool matchesIgnored(const QHostAddress &source) const;
    void report(const QString &text);
    void logSource(const QString &event, const QHostAddress &address, quint16 port);
    bool loggingEnabled_ = true;
    QStringList sourceLogs_;
    quint64 sourceSuppressed_ = 0;
    void receiveUdpReply(QUdpSocket *socket, const QString &key);
    QHash<QHostAddress,bool> filterCache_;
    QVector<QPair<QHostAddress,int>> ignoredSubnets_;
    void acceptTcp();
    void receiveUdp();
    void expireUdp();
    struct Peer { QUdpSocket *socket; QHostAddress address; quint16 port; qint64 seen; bool queued=false; };
    RuleConfig cfg_;
    QTcpServer *tcp_ = nullptr;
    QUdpSocket *udp_ = nullptr;
    QHostAddress target_;
    QSet<TcpSession *> sessions_;
    QHash<QString, Peer> peers_;
    QTimer expiry_;
    QElapsedTimer clock_;
    quint64 up_ = 0, down_ = 0, ignored_ = 0, dropped_ = 0;
    qint64 lastLog_ = -1000;
    quint64 suppressed_ = 0;
    bool tcpQueued_=false, udpQueued_=false;
};
