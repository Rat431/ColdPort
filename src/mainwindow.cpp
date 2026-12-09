/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "ruledialog.h"
#include "internetdialog.h"
#include "ruleworker.h"
#include "piamonitor.h"
#include "vpnadapter.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QFileDialog>
#include <QFile>
#include <QSaveFile>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QStyle>
#include <QFontDatabase>
#include <QBrush>
#include <QColor>
#include <QSignalBlocker>
#include <QStringList>

namespace {
QString endpoint(const QString &host,quint16 port) {
    return (host.contains(':') ? QStringLiteral("[")+host+QStringLiteral("]") : host)+QLatin1Char(':')+QString::number(port);
}
QString bytes(quint64 n) {
    static const char *units[]={"B","KiB","MiB","GiB","TiB","PiB"}; double v=double(n); int u=0;
    while(v>=1024 && u<5){v/=1024;++u;} return QString::number(v,'f',u?1:0)+QLatin1Char(' ')+QString::fromLatin1(units[u]);
}
bool writeFile(const QString &path,const QByteArray &data,QString &error) {
    QSaveFile file(path); if(!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit()){error=file.errorString();return false;} return true;
}
}
MainWindow::MainWindow(QWidget *parent):QMainWindow(parent),ui(std::make_unique<Ui::MainWindow>()) {
    ui->setupUi(this);
    logTitle_=ui->logTitle->text();
    logPlaceholder_=ui->logEdit->placeholderText();
    // Load before rule restoration/auto-start so disabled startup is silent.
    ui->actionEnableLogging->setChecked(QSettings().value("loggingEnabled",true).toBool());
    applyLoggingEnabled(ui->actionEnableLogging->isChecked());
    connect(ui->actionEnableLogging,&QAction::toggled,this,[this](bool enabled){
        applyLoggingEnabled(enabled);
        QSettings settings;
        settings.setValue("loggingEnabled",enabled);
        settings.sync();
        if(settings.status()!=QSettings::NoError)
            QMessageBox::warning(this,tr("Settings not saved"),tr("The logging setting applies now but may not be retained after restart."));
    });
    pia_=new PiaMonitor(this);
    connect(pia_,&PiaMonitor::snapshot,this,&MainWindow::applyPia);
    setWindowIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    ui->splitter->setSizes({330,150}); ui->logEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *header=ui->rulesTable->horizontalHeader(); header->setSectionResizeMode(QHeaderView::Interactive); header->setDefaultSectionSize(112); header->setSectionResizeMode(0,QHeaderView::Stretch); header->resizeSection(2,155); header->resizeSection(3,155); ui->rulesTable->verticalHeader()->hide();
    connect(ui->internetButton,&QPushButton::clicked,this,[this]{
        const int i=selected(); if(i<0||i>=entries_.size())return;
        if(!entries_[i].cfg.vpnAdapter.isEmpty())return;
        InternetDialog dialog(entries_[i].cfg,entries_[i].engine!=nullptr,this);
        connect(&dialog,&InternetDialog::message,this,&MainWindow::log); dialog.exec();
    });
    connect(ui->addButton,&QPushButton::clicked,this,&MainWindow::addRule);
    connect(ui->editButton,&QPushButton::clicked,this,&MainWindow::editRule);
    connect(ui->removeButton,&QPushButton::clicked,this,&MainWindow::removeRule);
    connect(ui->clearRulesButton,&QPushButton::clicked,this,&MainWindow::clearRules);
    connect(ui->startButton,&QPushButton::clicked,this,[this]{startRule(selected());});
    connect(ui->stopButton,&QPushButton::clicked,this,[this]{stopRule(selected());});
    connect(ui->startAllButton,&QPushButton::clicked,this,&MainWindow::startAll);
    connect(ui->stopAllButton,&QPushButton::clicked,this,&MainWindow::stopAll);
    connect(ui->rulesTable,&QTableWidget::itemSelectionChanged,this,&MainWindow::updateButtons);
    connect(ui->rulesTable,&QTableWidget::cellDoubleClicked,this,[this](int,int){editRule();});
    connect(ui->clearLogButton,&QPushButton::clicked,ui->logEdit,&QPlainTextEdit::clear);
    connect(ui->saveLogButton,&QPushButton::clicked,this,&MainWindow::saveLog);
    connect(ui->actionImport,&QAction::triggered,this,&MainWindow::importRules);
    connect(ui->actionExport,&QAction::triggered,this,&MainWindow::exportRules);
    connect(ui->actionQuit,&QAction::triggered,this,&MainWindow::quit);
    connect(ui->actionTray,&QAction::triggered,this,&MainWindow::hideToTray);
    connect(ui->actionHideOnClose,&QAction::toggled,this,[this](bool){save();});
    connect(ui->actionAbout,&QAction::triggered,this,[this]{QMessageBox::about(this,tr("ColdPort"),tr("ColdPort 1.7\nTCP and UDP application-level proxy.\nBuilt with Qt 6 Widgets and Qt Network.\nCopyright (c) 2026 Rat431 development.\nMIT License."));});
    if(QSystemTrayIcon::isSystemTrayAvailable()) {
        tray_=new QSystemTrayIcon(windowIcon(),this); tray_->setToolTip(tr("ColdPort")); auto *menu=new QMenu(this);
        menu->addAction(tr("Show window"),this,[this]{showNormal();raise();activateWindow();});
        menu->addAction(tr("Start all"),this,&MainWindow::startAll); menu->addAction(tr("Stop all"),this,&MainWindow::stopAll);
        menu->addSeparator(); menu->addAction(tr("Quit"),this,&MainWindow::quit); tray_->setContextMenu(menu); tray_->show();
        connect(tray_,&QSystemTrayIcon::activated,this,[this](QSystemTrayIcon::ActivationReason reason){if(reason==QSystemTrayIcon::DoubleClick){showNormal();raise();activateWindow();}});
    } else {ui->actionTray->setEnabled(false);ui->actionHideOnClose->setEnabled(false);}
    connect(&vpnTimer_,&QTimer::timeout,this,&MainWindow::reconcileVpn);vpnTimer_.setInterval(1000);
    load(); for(int i=0;i<entries_.size();++i) if(entries_[i].cfg.autoStart)startRule(i);
    connect(&statsTimer_,&QTimer::timeout,this,&MainWindow::refresh);statsTimer_.start(1000);refresh();log(tr("Application ready."));
}
MainWindow::~MainWindow(){ pia_->setActive(false); vpnTimer_.stop(); statsTimer_.stop(); for(auto &e:entries_){if(e.engine) disconnect(e.engine,nullptr,this,nullptr);delete e.engine;e.engine=nullptr;} }
int MainWindow::selected() const { return ui->rulesTable->selectedItems().isEmpty() ? -1 : ui->rulesTable->currentRow(); }
QStringList MainWindow::ruleNames(int exceptIndex) const {
    QStringList names;
    for (int i = 0; i < entries_.size(); ++i)
        if (i != exceptIndex) names.append(entries_[i].cfg.name);
    return names;
}
void MainWindow::appendRule(const RuleConfig &cfg){
    entries_.append(Entry{cfg,nullptr,{},0,0});int row=ui->rulesTable->rowCount();ui->rulesTable->insertRow(row);
    for(int col=0;col<ui->rulesTable->columnCount();++col)ui->rulesTable->setItem(row,col,new QTableWidgetItem);
    refreshRow(row);
}
void MainWindow::addRule(){
    if(entries_.size()>=256){QMessageBox::warning(this,tr("Rule limit"),tr("Maximum 256 rules."));return;}
    RuleDialog dlg(RuleConfig{},this);dlg.setExistingRuleNames(ruleNames());if(dlg.exec()!=QDialog::Accepted)return;appendRule(dlg.config());ui->rulesTable->selectRow(entries_.size()-1);save();refresh();
}
void MainWindow::editRule(){int i=selected();if(i<0||entries_[i].engine||entries_[i].vpnArmed)return;RuleDialog dlg(entries_[i].cfg,this);dlg.setExistingRuleNames(ruleNames(i));if(dlg.exec()!=QDialog::Accepted)return;entries_[i].cfg=dlg.config();entries_[i].error.clear();entries_[i].up=entries_[i].down=entries_[i].ignored=entries_[i].dropped=0;save();refresh();}
void MainWindow::removeRule(){int i=selected();if(i<0)return;if(QMessageBox::question(this,tr("Remove rule"),tr("Remove '%1' and stop its active connections? Any external router mappings must be removed separately (Internet access…).").arg(entries_[i].cfg.name))!=QMessageBox::Yes)return;stopRule(i);entries_.removeAt(i);ui->rulesTable->removeRow(i);save();refresh();}
void MainWindow::clearRules() {
    if (entries_.isEmpty()) return;
    const auto count = entries_.size();
    if (QMessageBox::warning(this, tr("Clear all rules"),
            tr("Permanently remove all %1 forwarding rule(s)?\n\n"
               "All active connections and VPN monitoring will stop. The saved rule list will be erased. "
               "Existing activity logs will be kept.\n\n"
               "External UPnP router mappings and firewall rules must be removed separately; "
               "cancel and remove any mappings first if necessary.").arg(count),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    // Disarm all VPN rules before stopping workers so no listener can restart.
    for (auto &entry : entries_) {
        entry.vpnArmed = false;
        entry.vpnStatus.clear();
    }
    updatePiaMonitor();
    // Stop and join each worker without refreshing the table for every rule.
    for (int i = 0; i < entries_.size(); ++i)
        stopEngine(i);
    entries_.clear();
    {
        const QSignalBlocker blocker(ui->rulesTable);
        ui->rulesTable->setRowCount(0);
    }
    updateButtons();
    refresh();
    if (save()) {
        log(tr("Cleared all %1 rule(s).").arg(count));
    } else {
        QMessageBox::warning(this, tr("Settings not saved"),
            tr("Rules were cleared from the running application, but the empty list could not be saved. "
               "Old rules may reappear after restarting ColdPort. Check settings storage permissions."));
    }
}
void MainWindow::startRule(int i){
    if(i<0||i>=entries_.size()||entries_[i].engine||entries_[i].vpnArmed)return;
    auto &e=entries_[i];
    if(!e.cfg.vpnAdapter.isEmpty()){
        e.vpnArmed=true;e.error.clear();e.vpnStatus=tr("Waiting for VPN adapter");
        log(tr("%1: monitoring selected VPN adapter").arg(e.cfg.name));
        updatePiaMonitor();reconcileVpn();return;
    }
    startEngine(i,e.cfg);
}
void MainWindow::startEngine(int i,const RuleConfig &runtime){
    auto &e=entries_[i];const auto previousError=e.error;e.error.clear();
    // Avoid competing listeners on the same local endpoint even on platforms
    // where native socket reuse might allow an ambiguous second bind.
    for(int j=0;j<entries_.size();++j){
        if(j==i)continue;const auto &other=entries_[j];
        if(other.engine&&other.cfg.protocol==runtime.protocol&&other.actualPort==runtime.listenPort&&
           QHostAddress(other.actualAddress)==QHostAddress(runtime.listenAddress)){
            e.error=tr("Another rule already listens on this protocol and endpoint.");
            if(previousError!=e.error)log(e.cfg.name+QStringLiteral(": ")+e.error);
            refresh();return;
        }
    }
    auto *engine=new RuleWorker(runtime,this);
    engine->setLoggingEnabled(loggingEnabled_);
    connect(engine,&RuleWorker::message,this,[this,name=e.cfg.name](const QString &msg){log(name+QStringLiteral(": ")+msg);});
    connect(engine,&RuleWorker::sourceMessages,this,[this,name=e.cfg.name](const QStringList &lines){
        if (!loggingEnabled_) return;
        QStringList output; output.reserve(lines.size());
        for (auto line:lines) {
            // Insert the rule name after the worker-side event timestamp.
            const auto pos=line.indexOf(QStringLiteral("  "));
            if (pos>=0) line.insert(pos+2,name+QStringLiteral(": "));
            else line.prepend(name+QStringLiteral(": "));
            output.append(line);
        }
        if (!output.isEmpty()) ui->logEdit->appendPlainText(output.join(QLatin1Char('\n')));
    });
    QString error;if(!engine->start(error)){delete engine;e.error=error;if(!e.vpnArmed||previousError!=error)log(e.cfg.name+QStringLiteral(": start failed: ")+error);}else{e.engine=engine;e.actualAddress=runtime.listenAddress;e.actualPort=runtime.listenPort;e.up=e.down=e.ignored=e.dropped=0;log(tr("Started %1: %2 → %3").arg(e.cfg.name,endpoint(runtime.listenAddress,runtime.listenPort),endpoint(runtime.targetHost,runtime.targetPort)));}refresh();
}
void MainWindow::stopEngine(int i){
    auto &e=entries_[i];
    if(e.engine){e.engine->stop();e.up=e.engine->uploaded();e.down=e.engine->downloaded();e.ignored=e.engine->ignored();e.dropped=e.engine->dropped();delete e.engine;e.engine=nullptr;log(tr("Stopped %1").arg(e.cfg.name));}
    e.actualAddress.clear();e.actualPort=0;
}
void MainWindow::stopRule(int i){
    if(i<0||i>=entries_.size())return;auto &e=entries_[i];
    e.vpnArmed=false;e.vpnStatus.clear();stopEngine(i);e.error.clear();updatePiaMonitor();refresh();
}
void MainWindow::updatePiaMonitor(){
    bool any=false, automatic=false;
    for(const auto &e:entries_){any|=e.vpnArmed;automatic|=e.vpnArmed&&e.cfg.piaAutoPort;}
    if(!automatic){piaPort_=0;piaStatus_.clear();}
    pia_->setActive(automatic);
    if(any&&!vpnTimer_.isActive())vpnTimer_.start();
    else if(!any)vpnTimer_.stop();
}
void MainWindow::applyPia(quint16 port,const QString &status){
    piaPort_=port;piaStatus_=status;reconcileVpn();
}
void MainWindow::reconcileVpn(){
    for(int i=0;i<entries_.size();++i){
        auto &e=entries_[i];if(!e.vpnArmed)continue;
        const quint16 port=e.cfg.piaAutoPort?piaPort_:e.cfg.listenPort;
        const auto address=VpnAdapter::resolve(e.cfg.vpnAdapter,e.cfg.vpnAddress,e.cfg.piaAutoPort);
        QString nextStatus;
        if(address.isEmpty())nextStatus=tr("Selected VPN adapter/IP unavailable or ambiguous. Select an explicit bind IP if needed.");
        else if(!port)nextStatus=piaStatus_.isEmpty()?tr("Waiting for PIA assigned port"):piaStatus_;
        else nextStatus=tr("VPN endpoint: %1").arg(endpoint(address,port));
        if(e.vpnStatus!=nextStatus){e.vpnStatus=nextStatus;log(e.cfg.name+QStringLiteral(": ")+nextStatus);}
        if(!port||address.isEmpty()){
            stopEngine(i);e.error.clear();continue;
        }
        if(e.engine&&e.actualPort==port&&e.actualAddress==address)continue;
        stopEngine(i);
        RuleConfig runtime=e.cfg;runtime.vpnAdapter.clear();runtime.vpnAddress.clear();runtime.piaAutoPort=false;runtime.listenAddress=address;runtime.listenPort=port;
        startEngine(i,runtime);
    }
    refresh();
}
void MainWindow::startAll(){for(int i=0;i<entries_.size();++i)startRule(i);}
void MainWindow::stopAll(){for(int i=0;i<entries_.size();++i)stopRule(i);}
void MainWindow::refreshRow(int i){
    const auto &e=entries_[i];const auto &r=e.cfg;
    const QStringList values{r.name,r.protocol,r.vpnAdapter.isEmpty()?endpoint(r.listenAddress,r.listenPort):(e.engine?endpoint(e.actualAddress,e.actualPort)+QStringLiteral(" (VPN)"):(r.piaAutoPort?tr("Automatic VPN port"):tr("VPN port %1").arg(r.listenPort))),endpoint(r.targetHost,r.targetPort),r.autoStart?tr("Yes"):tr("No"),e.engine?tr("Running"):(e.error.isEmpty()?(e.vpnArmed?tr("Waiting for VPN"):tr("Stopped")):tr("Error")),QStringLiteral("%1 / %2").arg(e.engine?e.engine->sessionCount():0).arg(r.maxSessions),bytes(e.engine?e.engine->uploaded():e.up),bytes(e.engine?e.engine->downloaded():e.down),QString::number(e.engine?e.engine->ignored():e.ignored),QString::number(e.engine?e.engine->dropped():e.dropped),bytes(e.engine?e.engine->rate():0)+QStringLiteral("/s")};
    for(int c=0;c<values.size();++c){auto *item=ui->rulesTable->item(i,c);if(item->text()!=values[c])item->setText(values[c]);}
    ui->rulesTable->item(i,9)->setToolTip(tr("Rejected TCP connections or dropped UDP datagrams since last start. %1 ignore-list entries.").arg(r.ignoredSources.size()));
    ui->rulesTable->item(i,10)->setToolTip(tr("Application-observed overload rejections, TCP failures and UDP errors; excludes OS-level packet loss."));
    auto *status=ui->rulesTable->item(i,5);status->setToolTip(e.error.isEmpty()?e.vpnStatus:e.error+QStringLiteral("\n")+e.vpnStatus);status->setForeground(e.engine?QBrush(QColor("#21834a")):(!e.error.isEmpty()?QBrush(QColor("#c43c36")):QBrush()));
}
void MainWindow::refresh(){if (!isVisible() && tray_) return; int active=0,sessions=0;quint64 up=0,down=0;for(int i=0;i<entries_.size();++i){auto &e=entries_[i];if(e.engine){++active;sessions+=e.engine->sessionCount();up+=e.engine->uploaded();down+=e.engine->downloaded();}else{up+=e.up;down+=e.down;}refreshRow(i);}ui->activeLabel->setText(QStringLiteral("%1 / %2").arg(active).arg(entries_.size()));ui->sessionLabel->setText(QString::number(sessions));ui->upLabel->setText(bytes(up));ui->downLabel->setText(bytes(down));ui->statusbar->showMessage(tr("%1 active rule(s) · %2 session(s)").arg(active).arg(sessions));updateButtons();}
void MainWindow::updateButtons(){const int i=selected();const bool valid=i>=0&&i<entries_.size();const bool running=valid&&(entries_[i].engine||entries_[i].vpnArmed);ui->internetButton->setEnabled(valid&&entries_[i].cfg.vpnAdapter.isEmpty());ui->editButton->setEnabled(valid&&!running);ui->removeButton->setEnabled(valid);ui->clearRulesButton->setEnabled(!entries_.isEmpty());ui->startButton->setEnabled(valid&&!running);ui->stopButton->setEnabled(running);bool any=false,stopped=false;for(const auto &e:entries_){any|=e.engine!=nullptr||e.vpnArmed;stopped|=e.engine==nullptr&&!e.vpnArmed;}ui->startAllButton->setEnabled(stopped);ui->stopAllButton->setEnabled(any);}
void MainWindow::applyLoggingEnabled(bool enabled) {
    loggingEnabled_=enabled;
    for(auto &entry:entries_) if(entry.engine) entry.engine->setLoggingEnabled(enabled);
    ui->logTitle->setText(enabled ? logTitle_ : logTitle_+tr(" (logging disabled)"));
    ui->logEdit->setPlaceholderText(enabled ? logPlaceholder_ : tr("ColdPort logging is disabled. Enable it from Options."));
}
void MainWindow::log(const QString &msg){if(!loggingEnabled_)return;ui->logEdit->appendPlainText(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss")+QStringLiteral("  ")+msg);}
bool MainWindow::save(){QSettings s;QJsonArray rules;for(const auto &e:entries_)rules.append(e.cfg.toJson());s.setValue("rulesJson",QJsonDocument(QJsonObject{{"version",1},{"rules",rules}}).toJson(QJsonDocument::Compact));s.setValue("geometry",saveGeometry());s.setValue("hideOnClose",ui->actionHideOnClose->isChecked());s.sync();if(s.status()!=QSettings::NoError){log(tr("Could not save settings."));return false;}return true;}
void MainWindow::load(){QSettings s;const auto geo=s.value("geometry").toByteArray();if(!geo.isEmpty())restoreGeometry(geo);const auto data=s.value("rulesJson").toByteArray();if(!data.isEmpty()){QVector<RuleConfig> rules;QString err;QStringList renamed;if(RuleConfig::decodeRules(data,rules,err,&renamed)){
        for(const auto &r:rules)appendRule(r);
        if(!renamed.isEmpty()){
            s.setValue("rulesJsonBeforeDuplicateNameRepair",data);s.sync();
            for(const auto &change:renamed)log(tr("Duplicate saved rule name repaired: %1").arg(change));
            const auto notice=tr("Duplicate names in saved rules were renamed to keep every rule and distinguish log entries:\n%1").arg(renamed.join(QLatin1Char('\n')));
            QTimer::singleShot(0,this,[this,notice]{
                QMessageBox message(QMessageBox::Warning,tr("Duplicate saved rule names"),notice,QMessageBox::Ok,this);
                message.setTextFormat(Qt::PlainText);message.exec();
            });
        }
    }else log(tr("Saved configuration could not be loaded: %1").arg(err));}const QSignalBlocker blocker(ui->actionHideOnClose);ui->actionHideOnClose->setChecked(tray_&&s.value("hideOnClose",false).toBool());}
void MainWindow::importRules(){const auto path=QFileDialog::getOpenFileName(this,tr("Import rules"),{},tr("JSON files (*.json)"));if(path.isEmpty())return;QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>1024*1024){QMessageBox::warning(this,tr("Import failed"),tr("Cannot read file or file exceeds 1 MiB."));return;}QVector<RuleConfig> rules;QString err;if(!RuleConfig::decodeRules(f.readAll(),rules,err)){QMessageBox::warning(this,tr("Import failed"),err);return;}if(QMessageBox::question(this,tr("Replace rules"),tr("Replace existing rules and stop all forwarding? Imported rules will remain stopped until manually started or the next application launch."))!=QMessageBox::Yes)return;stopAll();entries_.clear();ui->rulesTable->setRowCount(0);for(const auto &r:rules)appendRule(r);save();refresh();log(tr("Imported %1 rule(s).").arg(rules.size()));}
void MainWindow::exportRules(){auto path=QFileDialog::getSaveFileName(this,tr("Export rules"),QStringLiteral("forwarding-rules.json"),tr("JSON files (*.json)"));if(path.isEmpty())return;QJsonArray rules;for(const auto &e:entries_)rules.append(e.cfg.toJson());QString err;if(!writeFile(path,QJsonDocument(QJsonObject{{"version",1},{"rules",rules}}).toJson(),err))QMessageBox::warning(this,tr("Export failed"),err);else log(tr("Rules exported."));}
void MainWindow::saveLog(){auto path=QFileDialog::getSaveFileName(this,tr("Save log"),QStringLiteral("forwarder.log"),tr("Log files (*.log *.txt)"));if(path.isEmpty())return;QString err;if(!writeFile(path,ui->logEdit->toPlainText().toUtf8(),err))QMessageBox::warning(this,tr("Save failed"),err);}
void MainWindow::hideToTray(){if(tray_){save();hide();}}
void MainWindow::quit(){quitting_=true;close();}
void MainWindow::closeEvent(QCloseEvent *event){if(!quitting_&&tray_&&ui->actionHideOnClose->isChecked()){event->ignore();hideToTray();return;}quitting_=true;save();stopAll();if(tray_)tray_->hide();event->accept();QApplication::quit();}
