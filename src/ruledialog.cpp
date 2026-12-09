/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "ruledialog.h"
#include "vpnadapter.h"
#include <QSignalBlocker>
#include "ui_ruledialog.h"
#include <QMessageBox>
#include <QRegularExpressionValidator>
#include <QShortcut>
#include <QKeySequence>
#include <QPushButton>
#include <QListWidget>
#include <QtNetwork/QNetworkInterface>

namespace {
// Lexical validation blocks invalid keys and paste; RuleConfig validates complete values.
QRegularExpressionValidator *validator(const QString &pattern, QObject *parent) {
    return new QRegularExpressionValidator(QRegularExpression(pattern),parent);
}
int number(const QLineEdit *edit, int minimum, int maximum) {
    bool ok=false; const int value=edit->text().toInt(&ok);
    return ok && edit->hasAcceptableInput() && value>=minimum && value<=maximum ? value : 0;
}
}
RuleDialog::RuleDialog(const RuleConfig &cfg,QWidget *parent):QDialog(parent),ui(std::make_unique<Ui::RuleDialog>()) {
    ui->setupUi(this);
    const QString ipPattern=QStringLiteral("[0-9A-Fa-f:.]{0,45}(?:%[0-9]{0,10})?");
    ui->listenCombo->setInsertPolicy(QComboBox::NoInsert);
    ui->listenCombo->setValidator(validator(ipPattern,ui->listenCombo));
    auto *udpValidator=validator(ipPattern,ui->targetEdit);
    auto *tcpValidator=validator(QStringLiteral("(?:[A-Za-z0-9.-]{0,254}|")+ipPattern+QStringLiteral(")"),ui->targetEdit);
    ui->listenPortEdit->setValidator(validator(QStringLiteral("[0-9]{1,5}"),ui->listenPortEdit));
    ui->targetPortEdit->setValidator(validator(QStringLiteral("[0-9]{1,5}"),ui->targetPortEdit));
    ui->timeoutEdit->setValidator(validator(QStringLiteral("[0-9]{1,4}"),ui->timeoutEdit));
    ui->maxSessionsEdit->setValidator(validator(QStringLiteral("[0-9]{1,5}"),ui->maxSessionsEdit));
    ui->tcpBufferEdit->setValidator(validator(QStringLiteral("[0-9]{1,4}"),ui->tcpBufferEdit));
    ui->maxSessionsEdit->setText(QString::number(cfg.maxSessions));
    ui->tcpBufferEdit->setText(QString::number(cfg.tcpBufferKiB));
    ui->ignoreEntryEdit->setValidator(validator(QStringLiteral("[0-9A-Fa-f:.]{0,45}(?:/[0-9]{0,3})?"),ui->ignoreEntryEdit));
    ui->nameEdit->setText(cfg.name); ui->protocolCombo->setCurrentText(cfg.protocol);
    ui->listenCombo->setCurrentText(cfg.listenAddress); ui->listenPortEdit->setText(QString::number(cfg.listenPort));
    ui->targetEdit->setText(cfg.targetHost); ui->targetPortEdit->setText(QString::number(cfg.targetPort));
    ui->timeoutEdit->setText(QString::number(cfg.udpTimeout)); ui->autoStartCheck->setChecked(cfg.autoStart);
    ui->logSourceIpCheck->setChecked(cfg.logSourceIp);
    ui->ignoredSourcesList->addItems(cfg.ignoredSources);
    auto populateAddresses=[this](const QString &saved){
        const QSignalBlocker blocker(ui->vpnAddressCombo);
        ui->vpnAddressCombo->clear();ui->vpnAddressCombo->addItem(tr("Automatic (unique IP)"),QString());
        const auto iface=QNetworkInterface::interfaceFromName(ui->vpnAdapterCombo->currentData().toString());
        for(const auto &ip:VpnAdapter::addresses(iface,ui->piaAutoCheck->isChecked()))ui->vpnAddressCombo->addItem(ip,ip);
        if(!saved.isEmpty() && ui->vpnAddressCombo->findData(saved)<0)ui->vpnAddressCombo->addItem(tr("Saved IP (unavailable): %1").arg(saved),saved);
        ui->vpnAddressCombo->setCurrentIndex(qMax(0,ui->vpnAddressCombo->findData(saved)));
    };
    auto populateAdapters=[this,populateAddresses](const QString &saved,const QString &address){
        const QSignalBlocker blocker(ui->vpnAdapterCombo);
        ui->vpnAdapterCombo->clear();ui->vpnAdapterCombo->addItem(tr("Select a VPN adapter"),QString());
        for(const auto &iface:QNetworkInterface::allInterfaces()){
            if(iface.flags().testFlag(QNetworkInterface::IsLoopBack))continue;
            const auto ips=VpnAdapter::addresses(iface);
            ui->vpnAdapterCombo->addItem(iface.humanReadableName()+QStringLiteral(" [")+(ips.isEmpty()?tr("no usable IP"):ips.join(QStringLiteral(", ")))+QStringLiteral("]"),iface.name());
        }
        if(!saved.isEmpty() && ui->vpnAdapterCombo->findData(saved)<0)ui->vpnAdapterCombo->addItem(tr("Saved adapter (unavailable): %1").arg(saved),saved);
        ui->vpnAdapterCombo->setCurrentIndex(qMax(0,ui->vpnAdapterCombo->findData(saved)));populateAddresses(address);
    };
    ui->piaAutoCheck->setChecked(cfg.piaAutoPort);
    populateAdapters(cfg.vpnAdapter,cfg.vpnAddress);
    ui->vpnModeCheck->setChecked(!cfg.vpnAdapter.isEmpty());
    auto updateVpn=[this]{
        const bool enabled=ui->vpnModeCheck->isChecked();
        const bool automatic=enabled&&ui->piaAutoCheck->isChecked();
        ui->vpnAdapterCombo->setEnabled(enabled);ui->vpnAdapterLabel->setEnabled(enabled);ui->vpnHint->setVisible(enabled);
        ui->vpnAddressCombo->setEnabled(enabled);ui->vpnAddressLabel->setEnabled(enabled);ui->refreshAdaptersButton->setEnabled(enabled);ui->piaAutoCheck->setEnabled(enabled);
        ui->listenCombo->setEnabled(!enabled);ui->listenAddressLabel->setEnabled(!enabled);
        ui->listenPortEdit->setEnabled(!automatic);ui->listenPortLabel->setEnabled(!automatic);
    };
    connect(ui->vpnModeCheck,&QCheckBox::toggled,this,updateVpn);
    connect(ui->piaAutoCheck,&QCheckBox::toggled,this,[this,populateAddresses,updateVpn]{populateAddresses(ui->vpnAddressCombo->currentData().toString());updateVpn();});
    connect(ui->vpnAdapterCombo,qOverload<int>(&QComboBox::currentIndexChanged),this,[populateAddresses]{populateAddresses(QString());});
    connect(ui->refreshAdaptersButton,&QPushButton::clicked,this,[this,populateAdapters]{populateAdapters(ui->vpnAdapterCombo->currentData().toString(),ui->vpnAddressCombo->currentData().toString());});
    updateVpn();

    auto update=[this,udpValidator,tcpValidator]{
        const bool udp=ui->protocolCombo->currentText()=="UDP";
        ui->tcpBufferEdit->setEnabled(!udp); ui->tcpBufferLabel->setEnabled(!udp);
        ui->timeoutEdit->setEnabled(udp); ui->timeoutLabel->setEnabled(udp);
        ui->targetEdit->setValidator(udp ? udpValidator : tcpValidator);
        ui->targetEdit->setPlaceholderText(udp ? tr("192.168.1.10 or ::1") : tr("192.168.1.10 or example.local"));
    };
    connect(ui->protocolCombo,&QComboBox::currentTextChanged,this,update); update();
    connect(ui->addIgnoreButton,&QPushButton::clicked,this,[this]{addIgnoredSource();});
    connect(ui->ignoreEntryEdit,&QLineEdit::returnPressed,this,[this]{addIgnoredSource();});
    connect(ui->ignoreEntryEdit,&QLineEdit::textChanged,this,[this]{updateIgnoreButtons();});
    connect(ui->ignoredSourcesList,&QListWidget::itemSelectionChanged,this,&RuleDialog::updateIgnoreButtons);
    auto remove=[this]{for(auto *item:ui->ignoredSourcesList->selectedItems()) delete item; updateIgnoreButtons();};
    connect(ui->removeIgnoreButton,&QPushButton::clicked,this,remove);
    auto *del=new QShortcut(QKeySequence(Qt::Key_Delete),ui->ignoredSourcesList);
    del->setContext(Qt::WidgetShortcut); connect(del,&QShortcut::activated,this,remove);
    connect(ui->clearIgnoreButton,&QPushButton::clicked,this,[this]{ui->ignoredSourcesList->clear();updateIgnoreButtons();});
    updateIgnoreButtons();
    connect(ui->buttonBox,&QDialogButtonBox::accepted,this,&RuleDialog::accept);
    connect(ui->buttonBox,&QDialogButtonBox::rejected,this,&RuleDialog::reject);
}
RuleDialog::~RuleDialog()=default;
void RuleDialog::setExistingRuleNames(const QStringList &names) {
    existingRuleNames_ = names;
}
void RuleDialog::updateIgnoreButtons() {
    const int count=ui->ignoredSourcesList->count();
    ui->ignoreCountLabel->setText(tr("%1 / 1024 entries").arg(count));
    ui->addIgnoreButton->setEnabled(!ui->ignoreEntryEdit->text().isEmpty() && count<1024);
    ui->removeIgnoreButton->setEnabled(!ui->ignoredSourcesList->selectedItems().isEmpty());
    ui->clearIgnoreButton->setEnabled(count>0);
}
bool RuleDialog::addIgnoredSource() {
    const auto text=ui->ignoreEntryEdit->text();
    if (text.isEmpty()) return true;
    QPair<QHostAddress,int> subnet;
    if (!RuleConfig::parseIgnoredSource(text,subnet)) {
        QMessageBox::warning(this,tr("Invalid ignored IP"),tr("Enter a valid IPv4 or IPv6 address, optionally followed by a CIDR prefix."));
        ui->ignoreEntryEdit->setFocus(); return false;
    }
    for (int i=0;i<ui->ignoredSourcesList->count();++i) {
        QPair<QHostAddress,int> existing;
        auto *item=ui->ignoredSourcesList->item(i);
        if (RuleConfig::parseIgnoredSource(item->text(),existing) && existing.second==subnet.second && existing.first.protocol()==subnet.first.protocol() && subnet.first.isInSubnet(existing)) {
            ui->ignoredSourcesList->setCurrentItem(item); ui->ignoreEntryEdit->clear(); return true;
        }
    }
    if (ui->ignoredSourcesList->count()>=1024) {QMessageBox::warning(this,tr("List limit"),tr("Maximum 1024 entries per rule."));return false;}
    ui->ignoredSourcesList->addItem(text);
    ui->ignoredSourcesList->setCurrentRow(ui->ignoredSourcesList->count()-1);
    ui->ignoreEntryEdit->clear(); ui->ignoreEntryEdit->setFocus(); updateIgnoreButtons(); return true;
}
RuleConfig RuleDialog::config() const {
    RuleConfig r; r.name=ui->nameEdit->text().trimmed(); r.protocol=ui->protocolCombo->currentText();
    r.listenAddress=ui->listenCombo->currentText(); r.listenPort=quint16(number(ui->listenPortEdit,1,65535));
    r.targetHost=ui->targetEdit->text(); r.targetPort=quint16(number(ui->targetPortEdit,1,65535));
    r.maxSessions=number(ui->maxSessionsEdit,1,16384); r.tcpBufferKiB=number(ui->tcpBufferEdit,16,1024);
    r.udpTimeout=number(ui->timeoutEdit,5,3600); r.autoStart=ui->autoStartCheck->isChecked();
    r.logSourceIp=ui->logSourceIpCheck->isChecked();
    if(ui->vpnModeCheck->isChecked()){
        r.vpnAdapter=ui->vpnAdapterCombo->currentData().toString();
        r.vpnAddress=ui->vpnAddressCombo->currentData().toString();
        r.piaAutoPort=ui->piaAutoCheck->isChecked();
        r.listenAddress=QStringLiteral("127.0.0.1"); // unused until resolved
        if(r.piaAutoPort && !r.listenPort)r.listenPort=8080;
    }
    for(int i=0;i<ui->ignoredSourcesList->count();++i) r.ignoredSources.append(ui->ignoredSourcesList->item(i)->text());
    return r;
}
void RuleDialog::accept() {
    const auto name = ui->nameEdit->text().trimmed();
    if (RuleConfig::nameExists(name, existingRuleNames_)) {
        QMessageBox message(QMessageBox::Warning, tr("Duplicate rule name"),
            tr("A rule named '%1' already exists. Please choose a unique name.").arg(name),
            QMessageBox::Ok, this);
        message.setTextFormat(Qt::PlainText);
        message.exec();
        ui->nameEdit->setFocus();
        ui->nameEdit->selectAll();
        return;
    }
    if(ui->vpnModeCheck->isChecked() && ui->vpnAdapterCombo->currentData().toString().isEmpty()){
        QMessageBox::warning(this,tr("VPN adapter required"),tr("Select your VPN tunnel adapter."));return;
    }
    // Never silently discard an address typed but not yet added.
    if (!addIgnoredSource()) return;
    const auto error=config().validate(); if (!error.isEmpty()) { QMessageBox::warning(this,tr("Invalid rule"),error); return; }
    QDialog::accept();
}
