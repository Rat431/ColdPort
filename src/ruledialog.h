/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include "ruleconfig.h"
#include <QDialog>
#include <memory>
namespace Ui { class RuleDialog; }
class RuleDialog : public QDialog {
    Q_OBJECT
public:
    explicit RuleDialog(const RuleConfig &cfg, QWidget *parent=nullptr);
    ~RuleDialog() override;
    void setExistingRuleNames(const QStringList &names);
    RuleConfig config() const;
public slots:
    void accept() override;
private:
    bool addIgnoredSource();
    void updateIgnoreButtons();
    QStringList existingRuleNames_;
    std::unique_ptr<Ui::RuleDialog> ui;
};
