/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include <QString>
#include <QStringList>
#include <QtNetwork/QHostAddress>
#include <QPair>
#include <QJsonObject>
#include <QtGlobal>
#include <QByteArray>
#include <QVector>

struct RuleConfig {
    QString name = QStringLiteral("New rule");
    QString protocol = QStringLiteral("TCP");
    QString listenAddress = QStringLiteral("127.0.0.1");
    quint16 listenPort = 8080;
    QString targetHost = QStringLiteral("127.0.0.1");
    quint16 targetPort = 80;
    QString vpnAdapter; // Nonempty: bind only to a selected interface address.
    QString vpnAddress; // Empty: automatic; otherwise exact address on adapter.
    bool piaAutoPort = false; // Optional legacy provider-specific port discovery.
    bool autoStart = false;
    bool logSourceIp = true; // Bounded source-event logging, not packet tracing.
    int udpTimeout = 60;
    int maxSessions = 4096; // Per rule, TCP connections or UDP peers.
    int tcpBufferKiB = 64; // Per Qt read/write queue.
    QStringList ignoredSources; // Empty list permits all clients.
    static bool parseIgnoredSource(const QString &entry, QPair<QHostAddress,int> &subnet);
    // Names identify rules in the activity log; compare without case or outer whitespace.
    static bool nameExists(const QString &name, const QStringList &existingNames);
    // Strict for imports; passing renamed enables recovery of legacy saved duplicates.
    static bool decodeRules(const QByteArray &data, QVector<RuleConfig> &rules,
                            QString &error, QStringList *renamed = nullptr);
    QString validate() const;
    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &obj, RuleConfig &out, QString &error);
};
