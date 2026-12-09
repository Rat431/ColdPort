/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "piamonitor.h"
#include "vpnadapter.h"
#include <QtNetwork/QNetworkInterface>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QStringList>

PiaMonitor::PiaMonitor(QObject *parent):QObject(parent) {
    interval_.setSingleShot(true); interval_.setInterval(3000);
    timeout_.setSingleShot(true); timeout_.setInterval(2500);
    connect(&interval_,&QTimer::timeout,this,&PiaMonitor::poll);
    connect(&timeout_,&QTimer::timeout,this,[this]{timedOut_=true;process_.kill();});
    connect(&process_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,&PiaMonitor::completed);
    connect(&process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if(e==QProcess::FailedToStart) {timeout_.stop();if(active_)fail(tr("Could not start piactl"));}
    });
}
PiaMonitor::~PiaMonitor(){active_=false;interval_.stop();timeout_.stop();if(process_.state()!=QProcess::NotRunning){process_.kill();process_.waitForFinished(1000);}}
QString PiaMonitor::executable() {
#ifdef Q_OS_WIN
    for(const auto &root:{qEnvironmentVariable("ProgramW6432"),qEnvironmentVariable("ProgramFiles"),qEnvironmentVariable("ProgramFiles(x86)")}){
        if(root.isEmpty() || !QDir::isAbsolutePath(root))continue;
        const auto path=QDir(root).filePath(QStringLiteral("Private Internet Access/piactl.exe"));
        if(QFileInfo(path).isFile())return path;
    }
#elif defined(Q_OS_MACOS)
    const QString path=QStringLiteral("/Applications/Private Internet Access.app/Contents/MacOS/piactl");
    if(QFileInfo(path).isExecutable())return path;
#else
    const QString path=QStringLiteral("/opt/piavpn/bin/piactl");
    if(QFileInfo(path).isExecutable())return path;
#endif
    return {};
}
quint16 PiaMonitor::parsePort(const QString &text){
    static const QRegularExpression digits(QStringLiteral("\\A[0-9]{1,5}\\z"));
    const auto value=text.trimmed(); if(!digits.match(value).hasMatch())return 0;
    bool ok=false;const auto port=value.toUInt(&ok);return ok&&port>=1&&port<=65535?quint16(port):0;
}
QString PiaMonitor::adapterAddress(const QString &id){return VpnAdapter::resolve(id,{},true);}
void PiaMonitor::setActive(bool active){
    if(active==active_)return;
    active_=active;
    if(!active_){interval_.stop();timeout_.stop();if(process_.state()!=QProcess::NotRunning)process_.kill();return;}
    // Defer polling until the caller has finished updating its rule collection.
    interval_.start(0);
}
void PiaMonitor::poll(){
    if(!active_)return;
    if(process_.state()!=QProcess::NotRunning){interval_.start(100);return;}
    phase_=0;candidate_=0;request(QStringLiteral("connectionstate"));
}
void PiaMonitor::request(const QString &key){
    const auto path=executable();
    if(path.isEmpty()){fail(tr("piactl not found in the default PIA installation directory"));return;}
    timedOut_=false;
    process_.setProgram(path);process_.setArguments({QStringLiteral("get"),key});
    timeout_.start();process_.start();
}
void PiaMonitor::fail(const QString &status){
    if(!active_)return;
    emit snapshot(0,status);if(active_)interval_.start(3000);
}
void PiaMonitor::completed(int code,QProcess::ExitStatus exit){
    timeout_.stop();const auto output=QString::fromUtf8(process_.readAllStandardOutput()).trimmed();process_.readAllStandardError();
    if(!active_)return;
    if(timedOut_||exit!=QProcess::NormalExit||code!=0){fail(tr("piactl query failed or timed out"));return;}
    if(phase_==0){
        if(output.compare(QStringLiteral("Connected"),Qt::CaseInsensitive)!=0){fail(tr("VPN not connected: %1").arg(output.left(80)));return;}
        phase_=1;request(QStringLiteral("portforward"));return;
    }
    if(phase_==1){
        candidate_=parsePort(output);
        if(!candidate_){fail(tr("PIA port unavailable: %1").arg(output.left(80)));return;}
        // Recheck connection status before accepting an assigned port.
        phase_=2;request(QStringLiteral("connectionstate"));return;
    }
    if(output.compare(QStringLiteral("Connected"),Qt::CaseInsensitive)!=0){fail(tr("VPN connection changed"));return;}
    emit snapshot(candidate_,tr("PIA assigned port %1").arg(candidate_));
    if(active_)interval_.start(3000);
}
