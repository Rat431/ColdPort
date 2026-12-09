/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include "ruleconfig.h"
#include <QDialog>
#include <QProcess>
#include <QTimer>
#include <memory>
namespace Ui { class InternetDialog; }
class InternetDialog final : public QDialog {
    Q_OBJECT
public:
    InternetDialog(const RuleConfig &cfg, bool running, QWidget *parent=nullptr);
    ~InternetDialog() override;
    void reject() override;
signals:
    void message(const QString &text);
private:
    void refresh();
    void execute(const QString &operation);
    void finished(int exitCode, QProcess::ExitStatus exitStatus);
    QString firewallCommand() const;
    QString localIp() const;
    int externalPort() const;
    bool bindCompatible() const;
    std::unique_ptr<Ui::InternetDialog> ui;
    RuleConfig cfg_;
    bool running_, busy_=false, timedOut_=false;
    QString owner_, key_, operation_, externalAddress_;
    QProcess process_;
    QTimer timeout_;
};
