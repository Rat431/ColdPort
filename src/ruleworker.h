/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include "ruleconfig.h"
#include <QObject>
#include <QThread>
class Forwarder;
class QTimer;
// GUI-side facade. Sockets and their timers are constructed and destroyed in the worker.
class RuleWorker final : public QObject {
    Q_OBJECT
public:
    explicit RuleWorker(RuleConfig config, QObject *parent=nullptr);
    ~RuleWorker() override;
    bool start(QString &error);
    void stop();
    // GUI-thread only. Live changes do not restart forwarding.
    void setLoggingEnabled(bool enabled);
    quint64 uploaded() const { return up_; }
    quint64 downloaded() const { return down_; }
    quint64 ignored() const { return ignored_; }
    quint64 dropped() const { return dropped_; }
    quint64 rate() const { return rate_; }
    int sessionCount() const { return sessions_; }
signals:
    void message(const QString &text);
    void sourceMessages(const QStringList &lines);
private:
    RuleConfig cfg_;
    QThread thread_;
    QObject *anchor_=nullptr;
    Forwarder *engine_=nullptr; // worker-thread only while running
    QTimer *timer_=nullptr;     // worker-thread only while running
    quint64 up_=0, down_=0, ignored_=0, dropped_=0, rate_=0;
    int sessions_=0;
    quint64 generation_=0;
    bool loggingEnabled_=true; // GUI thread only
    quint64 logEpoch_=0;       // GUI thread only
    quint64 workerLogEpoch_=0; // worker thread only
};
