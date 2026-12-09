/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include <QString>
#include <QStringList>
#include <QtNetwork/QNetworkInterface>
#include <QtNetwork/QHostAddress>

namespace VpnAdapter {
// No provider-specific assumptions. Only addresses on the selected interface.
QStringList addresses(const QNetworkInterface &iface, bool ipv4Only=false);
QString resolve(const QString &id, const QString &preferred={}, bool ipv4Only=false);
}
