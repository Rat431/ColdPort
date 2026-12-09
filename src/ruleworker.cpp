/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "ruleworker.h"
#include "forwarder.h"
#include <QElapsedTimer>
#include <QMetaObject>
#include <QTimer>
#include <utility>

RuleWorker::RuleWorker(RuleConfig config,QObject *parent):QObject(parent),cfg_(std::move(config)) {}
RuleWorker::~RuleWorker(){ stop(); }
void RuleWorker::setLoggingEnabled(bool enabled) {
    if (loggingEnabled_ == enabled) return;
    loggingEnabled_ = enabled;
    const auto epoch = ++logEpoch_;
    if (anchor_) {
        QMetaObject::invokeMethod(anchor_, [this,enabled,epoch]{
            workerLogEpoch_ = epoch;
            if (engine_) engine_->setLoggingEnabled(enabled);
        }, Qt::QueuedConnection);
    }
}
bool RuleWorker::start(QString &error) {
    error.clear(); if (anchor_) return true;
    up_=down_=ignored_=dropped_=rate_=0; sessions_=0;
    const auto generation=++generation_;
    anchor_=new QObject;
    anchor_->moveToThread(&thread_);
    connect(&thread_,&QThread::finished,anchor_,&QObject::deleteLater);
    thread_.start();
    bool ok=false;
    QMetaObject::invokeMethod(anchor_,[this,&ok,&error,generation,enabled=loggingEnabled_,epoch=logEpoch_]{
        workerLogEpoch_=epoch;
        engine_=new Forwarder(cfg_,anchor_);
        engine_->setLoggingEnabled(enabled);
        connect(engine_,&Forwarder::message,anchor_,[this,generation](const QString &text){
            const auto eventEpoch=workerLogEpoch_;
            QMetaObject::invokeMethod(this,[this,generation,eventEpoch,text]{
                if(generation==generation_ && loggingEnabled_ && eventEpoch==logEpoch_) emit message(text);
            },Qt::QueuedConnection);
        });
        ok=engine_->start(error);
        if(!ok) { delete engine_; engine_=nullptr; return; }
        timer_=new QTimer(anchor_);
        QElapsedTimer elapsed; elapsed.start();
        connect(timer_,&QTimer::timeout,anchor_,[this,generation,elapsed,previous=quint64(0)]() mutable {
            const auto up=engine_->uploaded(), down=engine_->downloaded(), ignored=engine_->ignored(), dropped=engine_->dropped();
            const int sessions=engine_->sessionCount();
            const auto sourceLogs=engine_->takeSourceLogs();
            const auto eventEpoch=workerLogEpoch_;
            const auto ms=qMax<qint64>(1,elapsed.restart());
            const auto rate=quint64(double(up+down-previous)*1000.0/double(ms));
            previous=up+down;
            QMetaObject::invokeMethod(this,[this,generation,up,down,ignored,dropped,sessions,rate,sourceLogs,eventEpoch]{
                if(generation!=generation_) return;
                up_=up; down_=down; ignored_=ignored; dropped_=dropped; sessions_=sessions; rate_=rate;
                if (loggingEnabled_ && eventEpoch==logEpoch_ && !sourceLogs.isEmpty()) emit sourceMessages(sourceLogs);
            },Qt::QueuedConnection);
        });
        timer_->start(1000);
    },Qt::BlockingQueuedConnection);
    if(!ok) stop();
    return ok;
}
void RuleWorker::stop() {
    if(!anchor_) return;
    ++generation_;
    // Snapshot final counters via local storage synchronized by blocking invocation.
    quint64 up=up_,down=down_,ignored=ignored_,dropped=dropped_;
    QStringList sourceLogs;
    quint64 eventEpoch=0;
    QMetaObject::invokeMethod(anchor_,[this,&up,&down,&ignored,&dropped,&sourceLogs,&eventEpoch]{
        eventEpoch=workerLogEpoch_;
        delete timer_; timer_=nullptr;
        if(engine_) {up=engine_->uploaded();down=engine_->downloaded();ignored=engine_->ignored();dropped=engine_->dropped();sourceLogs=engine_->takeSourceLogs();delete engine_;engine_=nullptr;}
    },Qt::BlockingQueuedConnection);
    thread_.quit(); thread_.wait(); anchor_=nullptr;
    up_=up;down_=down;ignored_=ignored;dropped_=dropped;rate_=0;sessions_=0;
    if (loggingEnabled_ && eventEpoch==logEpoch_ && !sourceLogs.isEmpty()) emit sourceMessages(sourceLogs);
}
