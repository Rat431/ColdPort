/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "vpnadapter.h"
namespace VpnAdapter {
QStringList addresses(const QNetworkInterface &iface, bool ipv4Only) {
    QStringList result;
    if (!iface.isValid() || !iface.flags().testFlag(QNetworkInterface::IsUp) || iface.flags().testFlag(QNetworkInterface::IsLoopBack)) return result;
    for (const auto &entry:iface.addressEntries()) {
        auto ip=entry.ip();
        if (ip.isNull() || ip.isLoopback() || ip.isLinkLocal() || ip.isMulticast() || ip==QHostAddress::AnyIPv4 || ip==QHostAddress::AnyIPv6 || ip==QHostAddress::Broadcast) continue;
        if (ip.protocol()!=QAbstractSocket::IPv4Protocol && (ipv4Only || ip.protocol()!=QAbstractSocket::IPv6Protocol)) continue;
        // Non-link-local IPv6 addresses need no zone for binding.
        if (ip.protocol()==QAbstractSocket::IPv6Protocol) ip.setScopeId({});
        result.append(ip.toString());
    }
    result.removeDuplicates(); return result;
}
QString resolve(const QString &id,const QString &preferred,bool ipv4Only) {
    if (id.isEmpty()) return {};
    const auto list=addresses(QNetworkInterface::interfaceFromName(id),ipv4Only);
    if (!preferred.isEmpty()) {
        const QHostAddress want(preferred);
        for (const auto &ip:list) if (QHostAddress(ip)==want) return ip;
        return {};
    }
    // Auto prefers a unique IPv4. For multiple candidates require an explicit IP.
    QStringList v4;
    for (const auto &ip:list) if (QHostAddress(ip).protocol()==QAbstractSocket::IPv4Protocol) v4.append(ip);
    if (v4.size()==1) return v4.first();
    if (!v4.isEmpty()) return {};
    return list.size()==1?list.first():QString();
}
}
