/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "internetdialog.h"
#include "ui_internetdialog.h"
#include <QtNetwork/QNetworkInterface>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QRegularExpressionValidator>
#include <QRegularExpression>
#include <QList>
#include <QPair>
#include <QSettings>
#include <QUuid>
#include <QDir>
#include <QCryptographicHash>
#include <QSignalBlocker>
#include <QSet>

namespace {
// No shell interpolation of user strings: all parameters are validated numeric
// values, fixed verbs, or a generated hexadecimal ownership identifier.
const char script[] = R"PS(
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
function Result($state,$message,$address='') {
    @{state=$state;message=$message;address=$address} | ConvertTo-Json -Compress
}
try {
    $nat = New-Object -ComObject HNetCfg.NATUPnP
    $maps = $nat.StaticPortMappingCollection
    if ($null -eq $maps) { throw 'No UPnP IPv4 gateway found. Enable UPnP on your own router or configure a manual mapping.' }
    # Enumerate before Add/Remove. Never intentionally replace another mapping.
    $existing = $null
    $expected = [int]$maps.Count
    $seen = 0
    foreach ($m in $maps) {
        if ($null -eq $m) { continue }
        $seen++
        if ([int]$m.ExternalPort -eq $ep -and [string]$m.Protocol -eq $proto) { $existing = $m }
    }
    if ($seen -ne $expected) { throw 'Router mapping enumeration incomplete; no change attempted.' }
    $owned = $false
    if ($null -ne $existing) {
        $owned = ([string]$existing.Description -ceq $tag -and [string]$existing.InternalClient -eq $ip -and [int]$existing.InternalPort -eq $lp)
    }
    if ($op -eq 'check') {
        if ($null -eq $existing) { Result 'absent' 'No mapping for this external port/protocol.' }
        elseif ($owned) { Result 'owned' ('Matching mapping exists. Enabled: '+$existing.Enabled) ([string]$existing.ExternalIPAddress) }
        else { Result 'conflict' ('Port already mapped to '+$existing.InternalClient+':'+$existing.InternalPort+'; not owned by this configuration.') }
    } elseif ($op -eq 'add') {
        if ($null -ne $existing) {
            if ($owned) { Result 'owned' ('Mapping already exists. Enabled: '+$existing.Enabled) ([string]$existing.ExternalIPAddress) }
            else { Result 'conflict' 'Existing mapping will not be overwritten.' }
        } else {
            $new = $maps.Add($ep,$proto,$lp,$ip,$true,$tag)
            if ($null -eq $new) { throw 'Router did not return a mapping. Check the router before retrying.' }
            if ([string]$new.InternalClient -ne $ip -or [int]$new.InternalPort -ne $lp -or [int]$new.ExternalPort -ne $ep -or [string]$new.Protocol -ne $proto -or [string]$new.Description -cne $tag -or !$new.Enabled) {
                Result 'unverified' 'Router returned a modified or disabled mapping. Inspect and remove manually if necessary.'
            } else { Result 'owned' 'Router reports mapping created and enabled. Internet reachability is not verified.' ([string]$new.ExternalIPAddress) }
        }
    } elseif ($op -eq 'remove') {
        if ($null -eq $existing) { Result 'absent' 'No mapping to remove.' }
        elseif (!$owned) { Result 'conflict' 'Refusing to remove a mapping not owned by this configuration.' }
        else { $maps.Remove($ep,$proto); Result 'removed' 'Router removal request succeeded. Check again to confirm.' }
    } else { throw 'Unknown operation.' }
} catch { Result 'error' ([string]$_.Exception.Message); exit 1 }
)PS";
QString psQuote(QString s) { return QStringLiteral("'")+s.replace(QStringLiteral("'"),QStringLiteral("''"))+QStringLiteral("'"); }
QString encodePowerShell(const QString &s) {
    QByteArray utf16; utf16.reserve(s.size()*2);
    for (QChar c:s) { const auto v=c.unicode(); utf16.append(char(v&255)); utf16.append(char(v>>8)); }
    return QString::fromLatin1(utf16.toBase64());
}
bool probablyPublicV4(const QString &s) {
    QHostAddress a(s); if(a.protocol()!=QAbstractSocket::IPv4Protocol) return false;
    const QList<QPair<QString,int>> reserved={{"0.0.0.0",8},{"10.0.0.0",8},{"100.64.0.0",10},{"127.0.0.0",8},{"169.254.0.0",16},{"172.16.0.0",12},{"192.0.0.0",24},{"192.0.2.0",24},{"192.168.0.0",16},{"198.18.0.0",15},{"198.51.100.0",24},{"203.0.113.0",24},{"224.0.0.0",3}};
    for(const auto &r:reserved) if(a.isInSubnet(QHostAddress(r.first),r.second)) return false;
    return true;
}
}
InternetDialog::InternetDialog(const RuleConfig &cfg,bool running,QWidget *parent):QDialog(parent),ui(std::make_unique<Ui::InternetDialog>()),cfg_(cfg),running_(running) {
    ui->setupUi(this);
    ui->summaryLabel->setText(tr("Rule: %1 | %2 | Local listener: %3:%4 | %5").arg(cfg_.name,cfg_.protocol,cfg_.listenAddress).arg(cfg_.listenPort).arg(running_?tr("Running"):tr("Stopped")));
    ui->externalPortEdit->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9]{1,5}")),this));
    QSettings s;
    owner_=s.value("internet/owner").toString();
    if(!QRegularExpression(QStringLiteral("^[0-9a-f]{32}$")).match(owner_).hasMatch()) {
        owner_=QUuid::createUuid().toString(QUuid::Id128); s.setValue("internet/owner",owner_); s.sync();
        if(s.status()!=QSettings::NoError) owner_.clear();
    }
    key_=QStringLiteral("internet/rules/")+QString::fromLatin1(QCryptographicHash::hash((cfg_.protocol+":"+cfg_.listenAddress+":"+QString::number(cfg_.listenPort)).toUtf8(),QCryptographicHash::Sha256).toHex());
    ui->externalPortEdit->setText(QString::number(s.value(key_+"/externalPort",cfg_.listenPort).toInt()));
    QSet<QString> seen;
    for(const auto &iface:QNetworkInterface::allInterfaces()) {
        if(!iface.flags().testFlag(QNetworkInterface::IsUp)||iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
        for(const auto &e:iface.addressEntries()) {
            const auto ip=e.ip(); if(ip.protocol()!=QAbstractSocket::IPv4Protocol||ip.isLoopback()||ip.isLinkLocal()||seen.contains(ip.toString())) continue;
            seen.insert(ip.toString()); ui->localIpCombo->addItem(ip.toString()+" — "+iface.humanReadableName(),ip.toString());
        }
    }
    const auto previous=s.value(key_+"/localIp").toString();
    // Keep a previous address available for removal after DHCP changes, but never
    // create a mapping unless the address is still assigned to this machine.
    if(!previous.isEmpty()&&!seen.contains(previous)) {
        const QHostAddress old(previous);
        if(old.protocol()==QAbstractSocket::IPv4Protocol&&old.toString()==previous&&!old.isLoopback()&&!old.isNull()) ui->localIpCombo->addItem(previous+tr(" — saved, not currently assigned"),previous);
    }
    int index=ui->localIpCombo->findData(previous.isEmpty()?cfg_.listenAddress:previous); if(index>=0) ui->localIpCombo->setCurrentIndex(index);
    timeout_.setSingleShot(true); timeout_.setInterval(25000);
    connect(&timeout_,&QTimer::timeout,this,[this]{timedOut_=true;process_.kill();});
    connect(&process_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,&InternetDialog::finished);
    connect(&process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart){timeout_.stop();busy_=false;ui->statusLabel->setText(tr("Cannot start Windows PowerShell: %1").arg(process_.errorString()));refresh();}});
    connect(ui->checkButton,&QPushButton::clicked,this,[this]{execute("check");});
    connect(ui->mapButton,&QPushButton::clicked,this,[this]{execute("add");});
    connect(ui->unmapButton,&QPushButton::clicked,this,[this]{execute("remove");});
    connect(ui->externalPortEdit,&QLineEdit::textChanged,this,[this]{externalAddress_.clear();ui->statusLabel->setText(tr("Router status not checked for current selection."));refresh();});
    connect(ui->localIpCombo,&QComboBox::currentIndexChanged,this,[this]{externalAddress_.clear();ui->statusLabel->setText(tr("Router status not checked for current selection."));refresh();});
    connect(ui->firewallButton,&QPushButton::clicked,this,[this]{QApplication::clipboard()->setText(firewallCommand());ui->statusLabel->setText(tr("Firewall command copied; review and run in an elevated PowerShell if needed."));});
    connect(ui->closeButton,&QPushButton::clicked,this,&InternetDialog::reject);
    refresh();
}
InternetDialog::~InternetDialog(){if(process_.state()!=QProcess::NotRunning){process_.kill();process_.waitForFinished(1000);}}
void InternetDialog::reject(){if(!busy_) QDialog::reject();}
QString InternetDialog::localIp() const{return ui->localIpCombo->currentData().toString();}
int InternetDialog::externalPort() const {bool ok=false; int p=ui->externalPortEdit->text().toInt(&ok);return ui->externalPortEdit->hasAcceptableInput()&&ok&&p>=1&&p<=65535?p:0;}
bool InternetDialog::bindCompatible() const {
    if(localIp().isEmpty()) return false;
    bool assigned=false; for(const auto &a:QNetworkInterface::allAddresses()) if(a==QHostAddress(localIp())) assigned=true;
    const QHostAddress bind(cfg_.listenAddress);
    return assigned&&(bind==QHostAddress::AnyIPv4||bind==QHostAddress(localIp()));
}
QString InternetDialog::firewallCommand() const {
    // Limit rule to application, local address, port and protocol. User chooses to run it.
    QString name=QStringLiteral("ColdPort %1 %2").arg(cfg_.protocol).arg(cfg_.listenPort);
    const QHostAddress bind(cfg_.listenAddress);
    const bool v4=bindCompatible();
    const QString ip=v4?localIp():((bind==QHostAddress::AnyIPv6||bind==QHostAddress::AnyIPv4)?QString():cfg_.listenAddress);
    return QStringLiteral("New-NetFirewallRule -DisplayName %1 -Direction Inbound -Action Allow -Program %2 -Protocol %3 -LocalPort %4%5 -Profile Private,Public").arg(psQuote(name),psQuote(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())),cfg_.protocol).arg(cfg_.listenPort).arg(ip.isEmpty()?QString():QStringLiteral(" -LocalAddress ")+psQuote(ip));
}
void InternetDialog::refresh(){
#ifdef Q_OS_WIN
    const bool windows=true;
#else
    const bool windows=false;
#endif
    const bool valid=externalPort()&&!localIp().isEmpty()&&!owner_.isEmpty()&&cfg_.validate().isEmpty();
    ui->localIpCombo->setEnabled(!busy_);ui->externalPortEdit->setEnabled(!busy_);ui->closeButton->setEnabled(!busy_);
    ui->checkButton->setEnabled(windows&&valid&&!busy_);ui->mapButton->setEnabled(windows&&valid&&!busy_&&running_&&bindCompatible());ui->unmapButton->setEnabled(windows&&valid&&!busy_);
    ui->firewallButton->setEnabled(windows&&!busy_&&!QHostAddress(cfg_.listenAddress).isLoopback());
    QString text=tr("Manual IPv4 router setup: map WAN %1 port %2 to %3:%4.\n").arg(cfg_.protocol).arg(externalPort()).arg(localIp().isEmpty()?tr("your Windows LAN IPv4"):localIp()).arg(cfg_.listenPort);
    if(!bindCompatible())text+=tr("For IPv4 router forwarding, stop/edit the rule and bind to 0.0.0.0 or the selected current LAN IPv4 address, then start it.\n");
    if(!running_)text+=tr("Start the forwarding rule before opening a new router mapping.\n");
    text+=tr("Allow the listener through Windows Firewall if needed (review copied command; administrator required). Test from a separate Internet connection, not the same Wi-Fi. UDP requires an application-level reply.\nDirect public IP / IPv6: bind to the assigned public address (or the matching wildcard), allow inbound traffic in the host and router firewall, and connect to the listener port directly. IPv6 router pinholes are not automated.\nCGNAT, double NAT or ISP filtering may prevent inbound access. UPnP does not bypass them.\nMappings are NOT removed on Stop or Exit; remove explicitly here or in the router. If you delete/edit a rule, remove its old mapping first.");
    if(!windows)text+=tr("\nAutomatic UPnP currently requires Windows PowerShell; manual instructions remain available.");
    if(!externalAddress_.isEmpty())text+=tr("\nRouter-reported WAN IP: %1. %2").arg(externalAddress_,probablyPublicV4(externalAddress_)?tr("Public-looking address, not proof of reachability."):tr("Non-public or unrecognized address; upstream NAT may block Internet access."));
    ui->instructionsEdit->setPlainText(text);
}
void InternetDialog::execute(const QString &op){
    if(busy_||!externalPort()||owner_.isEmpty()||localIp().isEmpty()||!cfg_.validate().isEmpty())return;
    if(op=="add"&&(!running_||!bindCompatible()))return;
    if(op!="check"&&QMessageBox::question(this,tr("Confirm router change"),op=="add"?tr("Expose %1 port %2 on the router to %3:%4? This may make the destination service accessible to anyone on the Internet.").arg(cfg_.protocol).arg(externalPort()).arg(localIp()).arg(cfg_.listenPort):tr("Remove this application's matching router mapping?"))!=QMessageBox::Yes)return;
    QSettings s;s.setValue(key_+"/externalPort",externalPort());s.setValue(key_+"/localIp",localIp());s.sync();
    if(op=="add"&&s.status()!=QSettings::NoError){ui->statusLabel->setText(tr("Cannot save mapping settings; no router change attempted."));return;}
    operation_=op;busy_=true;timedOut_=false;externalAddress_.clear();ui->statusLabel->setText(tr("Contacting UPnP gateway…"));refresh();
    const QString prefix=QStringLiteral("$op=%1; $ep=%2; $proto=%3; $lp=%4; $ip=%5; $tag=%6;\n").arg(psQuote(op)).arg(externalPort()).arg(psQuote(cfg_.protocol)).arg(cfg_.listenPort).arg(psQuote(localIp()),psQuote(QStringLiteral("QPF-")+owner_));
    const QString exe=QDir(qEnvironmentVariable("SystemRoot","C:/Windows")).filePath("System32/WindowsPowerShell/v1.0/powershell.exe");
    process_.start(exe,{"-NoLogo","-NoProfile","-NonInteractive","-EncodedCommand",encodePowerShell(prefix+QString::fromLatin1(script))});timeout_.start();
}
void InternetDialog::finished(int exitCode,QProcess::ExitStatus exitStatus){
    timeout_.stop();busy_=false;
    const auto data=process_.readAllStandardOutput();const auto err=process_.readAllStandardError();
    const auto obj=QJsonDocument::fromJson(data.trimmed()).object();
    QString msg;
    if(timedOut_)msg=tr("Router request timed out. Mapping state is unknown; inspect the router or check again.");
    else if(exitStatus!=QProcess::NormalExit||obj.value("state").toString().isEmpty())msg=tr("Router result unavailable (exit %1). Check manually. %2").arg(exitCode).arg(QString::fromUtf8(err).left(500));
    else {msg=obj.value("message").toString();externalAddress_=obj.value("address").toString();if(exitCode!=0)msg=tr("UPnP failed: ")+msg;}
    ui->statusLabel->setText(msg);emit message(tr("Internet %1 %2/%3: %4").arg(operation_,cfg_.protocol).arg(externalPort()).arg(msg));refresh();
}
