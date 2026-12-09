/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "ruleconfig.h"
#include <QtNetwork/QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QJsonValue>

namespace {
// Reject abbreviated, octal and hexadecimal IPv4 forms before Qt parses them.
bool strictIpv4(const QString &text) {
    const auto parts=text.split(QLatin1Char('.'));
    if (parts.size()!=4) return false;
    static const QRegularExpression octet(QStringLiteral("\\A(?:0|[1-9][0-9]{0,2})\\z"));
    for (const auto &part:parts) {
        if (!octet.match(part).hasMatch() || part.toInt()>255) return false;
    }
    return true;
}
bool strictAddress(const QString &text, QHostAddress &out, bool allowScope=true) {
    if (!text.contains(QLatin1Char(':'))) return strictIpv4(text) && out.setAddress(text);
    static const QRegularExpression ipv6(QStringLiteral("\\A[0-9A-Fa-f:.]{1,45}(?:%[0-9]{1,10})?\\z"));
    if (!ipv6.match(text).hasMatch()) return false;
    const auto parts=text.split(QLatin1Char('%'));
    if (parts.size()==2) {
        bool ok=false; parts[1].toUInt(&ok);
        if (!allowScope || !ok) return false;
    }
    const auto base=parts[0];
    if (base.contains(QLatin1Char('.')) && !strictIpv4(base.section(QLatin1Char(':'),-1))) return false;
    return out.setAddress(text) && out.protocol()==QAbstractSocket::IPv6Protocol;
}
bool strictHostname(QString host) {
    if (host.endsWith(QLatin1Char('.'))) host.chop(1);
    if (host.isEmpty() || host.size()>253) return false;
    // Do not let malformed numeric IP addresses fall back to DNS resolution.
    static const QRegularExpression numeric(QStringLiteral("\\A(?:[0-9]+|0[xX][0-9A-Fa-f]+)(?:\\.(?:[0-9]+|0[xX][0-9A-Fa-f]+))*\\z"));
    if (numeric.match(host).hasMatch()) return false;
    static const QRegularExpression label(QStringLiteral("\\A[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?\\z"));
    for (const auto &part:host.split(QLatin1Char('.'))) if (!label.match(part).hasMatch()) return false;
    return true;
}
}

bool RuleConfig::parseIgnoredSource(const QString &entry, QPair<QHostAddress,int> &subnet) {
    const auto parts=entry.split(QLatin1Char('/'));
    QHostAddress address;
    if (parts.size()>2 || !strictAddress(parts[0],address,false)) return false;
    const int bits=address.protocol()==QAbstractSocket::IPv4Protocol ? 32 : 128;
    int prefix=bits;
    if (parts.size()==2) {
        static const QRegularExpression digits(QStringLiteral("\\A[0-9]{1,3}\\z"));
        if (!digits.match(parts[1]).hasMatch()) return false;
        bool ok=false; prefix=parts[1].toInt(&ok);
        if (!ok || prefix<0 || prefix>bits) return false;
    }
    // Convert IPv4-mapped IPv6 entries into equivalent IPv4 subnets.
    if (bits==128 && prefix>=96) {
        const auto raw=address.toIPv6Address();
        bool mapped=raw[10]==255 && raw[11]==255;
        for (int i=0;i<10;++i) mapped=mapped && raw[i]==0;
        if (mapped) { address=QHostAddress(address.toIPv4Address()); prefix-=96; }
    }
    subnet=qMakePair(address,prefix);
    return true;
}
QString RuleConfig::validate() const {
    if (vpnAdapter.size()>512 || vpnAdapter.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f\\x7f]")))) return QStringLiteral("Invalid VPN adapter identifier.");
    if (vpnAdapter.isEmpty() && (piaAutoPort || !vpnAddress.isEmpty())) return QStringLiteral("Select a VPN adapter first.");
    if (!vpnAddress.isEmpty()) {
        QHostAddress ip;
        if (!strictAddress(vpnAddress,ip,false) || ip.isLoopback() || ip.isLinkLocal() || ip.isMulticast() || ip==QHostAddress::AnyIPv4 || ip==QHostAddress::AnyIPv6 || ip==QHostAddress::Broadcast || (piaAutoPort && ip.protocol()!=QAbstractSocket::IPv4Protocol)) return QStringLiteral("Invalid VPN bind address.");
    }
    if (name.trimmed().isEmpty()) return QStringLiteral("Enter a rule name.");
    if (protocol != "TCP" && protocol != "UDP") return QStringLiteral("Choose TCP or UDP.");
    QHostAddress bind, target;
    if (!strictAddress(listenAddress,bind)) return QStringLiteral("Listen address must be a numeric IPv4 or IPv6 address.");
    if (!listenPort || !targetPort) return QStringLiteral("Ports must be between 1 and 65535.");
    const bool numeric = strictAddress(targetHost,target);
    if (!numeric && (protocol == "UDP" || !strictHostname(targetHost)))
        return protocol == "UDP" ? QStringLiteral("UDP target must be a valid numeric IPv4 or IPv6 address.")
                                 : QStringLiteral("Target must be a valid IP address or DNS hostname (no URL, port, spaces or special characters).");
    if (numeric && (target == QHostAddress::Any || target == QHostAddress::AnyIPv4 || target == QHostAddress::AnyIPv6 || target.isMulticast() || target == QHostAddress::Broadcast))
        return QStringLiteral("Target must be a unicast address, not a wildcard, broadcast or multicast address.");
    if (vpnAdapter.isEmpty() && numeric && listenPort == targetPort && (bind == target || (target.isLoopback() && (bind == QHostAddress::AnyIPv4 || bind == QHostAddress::AnyIPv6))))
        return QStringLiteral("The target appears to point back to the same listener.");
    if (udpTimeout < 5 || udpTimeout > 3600) return QStringLiteral("UDP timeout must be 5–3600 seconds.");
    if (maxSessions < 1 || maxSessions > 16384) return QStringLiteral("Session limit must be 1–16384.");
    if (tcpBufferKiB < 16 || tcpBufferKiB > 1024) return QStringLiteral("TCP buffer must be 16–1024 KiB.");
    if (ignoredSources.size()>1024) return QStringLiteral("Maximum 1024 ignored IP addresses or subnets per rule.");
    for (const auto &entry:ignoredSources) {
        QPair<QHostAddress,int> subnet;
        if (!parseIgnoredSource(entry,subnet)) return QStringLiteral("Invalid ignored IP address or CIDR subnet: %1").arg(entry);
    }
    return {};
}
QJsonObject RuleConfig::toJson() const {
    return {{"name",name},{"protocol",protocol},{"listenAddress",listenAddress},{"listenPort",int(listenPort)},
            {"vpnAdapter",vpnAdapter},{"vpnAddress",vpnAddress},{"piaAutoPort",piaAutoPort},{"targetHost",targetHost},{"targetPort",int(targetPort)},{"autoStart",autoStart},{"logSourceIp",logSourceIp},{"udpTimeout",udpTimeout},{"maxSessions",maxSessions},{"tcpBufferKiB",tcpBufferKiB},{"ignoredSources",QJsonArray::fromStringList(ignoredSources)}};
}
bool RuleConfig::fromJson(const QJsonObject &o, RuleConfig &out, QString &error) {
    for (const auto &key : {"name","protocol","listenAddress","targetHost"}) {
        if (!o.value(key).isString()) { error = QStringLiteral("Missing or invalid field: %1").arg(QString::fromLatin1(key)); return false; }
    }
    const int lp = o.value("listenPort").toInt(-1), tp = o.value("targetPort").toInt(-1);
    if (lp < 1 || lp > 65535 || tp < 1 || tp > 65535) { error = QStringLiteral("Invalid port number."); return false; }
    RuleConfig r;
    r.name=o.value("name").toString().trimmed(); r.protocol=o.value("protocol").toString();
    r.listenAddress=o.value("listenAddress").toString(); r.listenPort=quint16(lp);
    r.targetHost=o.value("targetHost").toString(); r.targetPort=quint16(tp);
    if (o.contains("autoStart") && !o.value("autoStart").isBool()) { error=QStringLiteral("Invalid autoStart value."); return false; }
    if (o.contains("logSourceIp") && !o.value("logSourceIp").isBool()) { error=QStringLiteral("Invalid logSourceIp value."); return false; }
    if (o.contains("piaAdapter") && !o.value("piaAdapter").isString()) { error=QStringLiteral("Invalid piaAdapter value."); return false; }
    for (const auto *key:{"vpnAdapter","vpnAddress"}) if (o.contains(key) && !o.value(key).isString()) { error=QStringLiteral("Invalid VPN field.");return false; }
    if (o.contains("piaAutoPort") && !o.value("piaAutoPort").isBool()) {error=QStringLiteral("Invalid automatic port option.");return false;}
    // Old v1.6 rules retain their explicit PIA automatic behavior.
    r.vpnAdapter=o.contains("vpnAdapter")?o.value("vpnAdapter").toString():o.value("piaAdapter").toString();
    r.vpnAddress=o.value("vpnAddress").toString();
    r.piaAutoPort=o.contains("vpnAdapter")?o.value("piaAutoPort").toBool():!r.vpnAdapter.isEmpty();
    r.logSourceIp=o.value("logSourceIp").toBool(true);
    r.autoStart=o.value("autoStart").toBool(false); r.udpTimeout=o.value("udpTimeout").toInt(o.contains("udpTimeout") ? -1 : 60);
    r.maxSessions=o.value("maxSessions").toInt(o.contains("maxSessions") ? -1 : 4096);
    r.tcpBufferKiB=o.value("tcpBufferKiB").toInt(o.contains("tcpBufferKiB") ? -1 : 64);
    if (o.contains("ignoredSources")) {
        if (!o.value("ignoredSources").isArray()) { error=QStringLiteral("ignoredSources must be an array of IP addresses or CIDR strings."); return false; }
        const auto entries=o.value("ignoredSources").toArray();
        if (entries.size()>1024) { error=QStringLiteral("Too many ignored sources."); return false; }
        for (const auto &entry:entries) {
            if (!entry.isString()) { error=QStringLiteral("Invalid ignored source entry."); return false; }
            r.ignoredSources.append(entry.toString());
        }
        r.ignoredSources.removeDuplicates();
    }
    error=r.validate(); if (!error.isEmpty()) return false; out=r; return true;
}

bool RuleConfig::nameExists(const QString &name, const QStringList &existingNames) {
    const auto key = name.trimmed().toCaseFolded();
    for (const auto &existing : existingNames)
        if (existing.trimmed().toCaseFolded() == key) return true;
    return false;
}

bool RuleConfig::decodeRules(const QByteArray &data, QVector<RuleConfig> &rules,
                             QString &error, QStringList *renamed) {
    error.clear();
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(data, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Invalid JSON configuration."); return false;
    }
    const auto obj = doc.object();
    if (obj.value("version").toInt() != 1 || !obj.value("rules").isArray()) {
        error = QStringLiteral("Unsupported configuration format."); return false;
    }
    const auto list = obj.value("rules").toArray();
    if (list.size() > 256) { error = QStringLiteral("Maximum 256 rules."); return false; }
    QVector<RuleConfig> parsed;
    QStringList reservedNames, usedNames, changes;
    for (const auto &value : list) {
        RuleConfig cfg;
        if (!value.isObject() || !fromJson(value.toObject(), cfg, error)) {
            if (error.isEmpty()) error = QStringLiteral("Invalid rule entry.");
            return false;
        }
        parsed.append(cfg);
        reservedNames.append(cfg.name);
    }
    for (auto &cfg : parsed) {
        if (nameExists(cfg.name, usedNames)) {
            if (!renamed) {
                error = QStringLiteral("A rule named '%1' already exists. Rule names must be unique.").arg(cfg.name);
                return false;
            }
            // Legacy settings only: keep every rule, avoiding existing names and
            // respecting the editor's 100-character name limit.
            const auto original = cfg.name;
            int suffixNumber = 2;
            do {
                const auto suffix = QStringLiteral(" (%1)").arg(suffixNumber++);
                cfg.name = original.left(100 - suffix.size()) + suffix;
            } while (nameExists(cfg.name, reservedNames));
            reservedNames.append(cfg.name);
            changes.append(QStringLiteral("'%1' -> '%2'").arg(original, cfg.name));
        }
        usedNames.append(cfg.name);
    }
    rules = parsed;
    if (renamed) *renamed = changes;
    return true;
}
