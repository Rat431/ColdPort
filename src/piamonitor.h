/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QString>
#include <QtGlobal>

// Read-only integration with the installed PIA desktop client. No credentials,
// shell execution, UPnP, or direct calls to the PIA gateway.
class PiaMonitor final : public QObject {
    Q_OBJECT
public:
    explicit PiaMonitor(QObject *parent=nullptr);
    ~PiaMonitor() override;
    void setActive(bool active);
    static quint16 parsePort(const QString &text);
    static QString adapterAddress(const QString &id);
    static QString executable();
signals:
    void snapshot(quint16 port, const QString &status);
private:
    void poll();
    void request(const QString &key);
    void completed(int code,QProcess::ExitStatus exit);
    void fail(const QString &status);
    QProcess process_;
    QTimer interval_, timeout_;
    bool active_=false, timedOut_=false;
    int phase_=0;
    quint16 candidate_=0;
};
