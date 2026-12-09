/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#pragma once
#include "ruleconfig.h"
#include <QMainWindow>
#include <QVector>
#include <QTimer>
#include <memory>
class RuleWorker;
class PiaMonitor;
class QSystemTrayIcon;
class QCloseEvent;
namespace Ui { class MainWindow; }
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent=nullptr);
    ~MainWindow() override;
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    struct Entry { RuleConfig cfg; RuleWorker *engine=nullptr; QString error; quint64 up=0, down=0, ignored=0, dropped=0; bool vpnArmed=false; QString actualAddress; quint16 actualPort=0; QString vpnStatus; };
    int selected() const;
    QStringList ruleNames(int exceptIndex = -1) const;
    void appendRule(const RuleConfig &cfg);
    void addRule(); void editRule(); void removeRule(); void clearRules();
    void startRule(int index); void stopRule(int index); void startAll(); void stopAll();
    void startEngine(int index,const RuleConfig &runtime);
    void stopEngine(int index);
    void updatePiaMonitor();
    void applyPia(quint16 port,const QString &status);
    void reconcileVpn();
    QTimer vpnTimer_;
    quint16 piaPort_=0;
    QString piaStatus_;
    void refresh(); void refreshRow(int index); void updateButtons();
    void applyLoggingEnabled(bool enabled);
    void log(const QString &message); void load(); bool save();
    void importRules(); void exportRules(); void saveLog(); void hideToTray(); void quit();
    std::unique_ptr<Ui::MainWindow> ui;
    QVector<Entry> entries_;
    QTimer statsTimer_;
    PiaMonitor *pia_=nullptr;
    QSystemTrayIcon *tray_=nullptr;
    bool quitting_=false;
    bool loggingEnabled_=true;
    QString logTitle_;
    QString logPlaceholder_;
};
