/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "forwarder.h"
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtNetwork/QUdpSocket>
#include <QtNetwork/QNetworkDatagram>
#include <QtNetwork/QNetworkProxy>
#include <QVariant>
#include <QDateTime>
#include <functional>
#include <utility>

namespace {
constexpr int UdpBatch = 128;
constexpr int TcpBatch = 64;
constexpr int CacheLimit = 4096;
constexpr int SourceLogLimit = 32;
QString sourceEndpoint(const QHostAddress &address, quint16 port) {
    const auto host=address.toString();
    return (address.protocol()==QAbstractSocket::IPv6Protocol ? QStringLiteral("[")+host+QStringLiteral("]") : host)
        + QLatin1Char(':') + QString::number(port);
}
}

// Owns both ends. Backpressure bounds Qt's read and write queues per socket.
class TcpSession final : public QObject {
public:
    TcpSession(QTcpSocket *client, const RuleConfig &cfg, QObject *parent,
               std::function<void(bool,quint64)> count, std::function<void(QString)> log,
               std::function<void(TcpSession*)> finished)
        : QObject(parent), a_(client), b_(new QTcpSocket(this)), count_(std::move(count)),
          log_(std::move(log)), finished_(std::move(finished)), highWater_(qint64(cfg.tcpBufferKiB)*1024) {
        a_->setParent(this);
        a_->setReadBufferSize(highWater_); b_->setReadBufferSize(highWater_);
        b_->setProxy(QNetworkProxy::NoProxy);
        a_->setSocketOption(QAbstractSocket::KeepAliveOption,1);
        deadline_.setSingleShot(true);
        connect(&deadline_, &QTimer::timeout, this, [this]{ fail(QStringLiteral("TCP connection/drain timed out")); });
        connect(a_, &QTcpSocket::readyRead, this, [this]{ pump(a_,b_,true); });
        connect(b_, &QTcpSocket::readyRead, this, [this]{ pump(b_,a_,false); });
        connect(b_, &QTcpSocket::bytesWritten, this, [this](qint64){ pump(a_,b_,true); });
        connect(a_, &QTcpSocket::bytesWritten, this, [this](qint64){ pump(b_,a_,false); });
        connect(b_, &QTcpSocket::connected, this, [this]{ deadline_.stop(); b_->setSocketOption(QAbstractSocket::KeepAliveOption,1); pump(a_,b_,true); });
        connect(a_, &QTcpSocket::disconnected, this, [this]{ ended(a_,b_,true); });
        connect(b_, &QTcpSocket::disconnected, this, [this]{ ended(b_,a_,false); });
        auto watch = [this](QTcpSocket *s){ connect(s,&QTcpSocket::errorOccurred,this,[this,s](QAbstractSocket::SocketError e){
            if (e != QAbstractSocket::RemoteHostClosedError) fail(s->errorString());
        }); };
        watch(a_); watch(b_);
        deadline_.start(10000);
        // Defer start until the owner has registered this session.
        QTimer::singleShot(0,this,[this,cfg]{ if (!done_) b_->connectToHost(cfg.targetHost,cfg.targetPort); });
    }
private:
    void pump(QTcpSocket *src, QTcpSocket *dst, bool upload) {
        if (done_ || dst->state() != QAbstractSocket::ConnectedState) return;
        while (src->bytesAvailable() > 0 && dst->bytesToWrite() < highWater_) {
            auto data = src->read(qMin<qint64>(65536,highWater_-dst->bytesToWrite()));
            if (data.isEmpty()) break;
            const qint64 n = dst->write(data);
            if (n != data.size()) { fail(QStringLiteral("TCP write failed or was incomplete")); return; }
            count_(upload,quint64(n));
        }
        if (src->state()==QAbstractSocket::UnconnectedState && src->bytesAvailable()==0) dst->disconnectFromHost();
    }
    void ended(QTcpSocket *src, QTcpSocket *dst, bool upload) {
        if (done_) return;
        if (dst->state()==QAbstractSocket::UnconnectedState) { finish(); return; }
        if (dst->state()!=QAbstractSocket::ConnectedState && dst->state()!=QAbstractSocket::ClosingState) { finish(); return; }
        deadline_.start(10000);
        pump(src,dst,upload);
        if (src->bytesAvailable()==0 && dst->state()==QAbstractSocket::ConnectedState) dst->disconnectFromHost();
    }
    void fail(const QString &reason) { if (!done_) { log_(QStringLiteral("TCP: ")+reason); finish(); } }
    void finish() {
        if (done_) return;
        done_=true; deadline_.stop(); a_->abort(); b_->abort(); finished_(this); deleteLater();
    }
    QTcpSocket *a_, *b_;
    QTimer deadline_;
    bool done_=false;
    std::function<void(bool,quint64)> count_;
    std::function<void(QString)> log_;
    std::function<void(TcpSession*)> finished_;
    const qint64 highWater_;
};

Forwarder::Forwarder(RuleConfig config, QObject *parent):QObject(parent),cfg_(std::move(config)) {
    connect(&expiry_,&QTimer::timeout,this,&Forwarder::expireUdp);
}
Forwarder::~Forwarder() { stop(); }
bool Forwarder::start(QString &error) {
    error.clear(); if (isRunning()) return true;
    if (!cfg_.vpnAdapter.isEmpty()) { error=QStringLiteral("VPN rules require a resolved VPN endpoint."); return false; }
    error=cfg_.validate(); if (!error.isEmpty()) return false;
    ignoredSubnets_.clear();
    for (const auto &entry:cfg_.ignoredSources) {
        QPair<QHostAddress,int> subnet;
        if (!RuleConfig::parseIgnoredSource(entry,subnet)) { error=QStringLiteral("Invalid ignored source: ")+entry; return false; }
        ignoredSubnets_.append(subnet);
    }
    sourceLogs_.clear(); sourceSuppressed_=0;
    filterCache_.clear(); up_=down_=ignored_=dropped_=suppressed_=0; lastLog_=-1000; clock_.start();
    const QHostAddress addr(cfg_.listenAddress);
    if (cfg_.protocol=="TCP") {
        tcp_=new QTcpServer(this); tcp_->setProxy(QNetworkProxy::NoProxy);
        tcp_->setMaxPendingConnections(qMin(cfg_.maxSessions,1024));
#if QT_VERSION >= QT_VERSION_CHECK(6,3,0)
        tcp_->setListenBacklogSize(4096);
#endif
        if (!tcp_->listen(addr,cfg_.listenPort)) { error=tcp_->errorString(); delete tcp_; tcp_=nullptr; return false; }
        connect(tcp_,&QTcpServer::newConnection,this,&Forwarder::acceptTcp);
        connect(tcp_,&QTcpServer::acceptError,this,[this](QAbstractSocket::SocketError){ report(QStringLiteral("Accept error: ")+tcp_->errorString()); });
    } else {
        target_.setAddress(cfg_.targetHost);
        udp_=new QUdpSocket(this); udp_->setProxy(QNetworkProxy::NoProxy);
        if (!udp_->bind(addr,cfg_.listenPort,QAbstractSocket::DontShareAddress)) { error=udp_->errorString(); delete udp_; udp_=nullptr; return false; }
        udp_->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,4*1024*1024);
        udp_->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption,4*1024*1024);
        connect(udp_,&QUdpSocket::readyRead,this,&Forwarder::receiveUdp);
        connect(udp_,&QUdpSocket::errorOccurred,this,[this](QAbstractSocket::SocketError){ report(QStringLiteral("UDP listener: ")+udp_->errorString()); });
        expiry_.start(1000);
    }
    return true;
}
void Forwarder::stop() {
    expiry_.stop(); tcpQueued_=udpQueued_=false;
    delete tcp_; tcp_=nullptr;
    const auto sessions=sessions_; sessions_.clear(); for (auto *s:sessions) delete s;
    const auto peers=peers_; peers_.clear(); for (const auto &p:peers) delete p.socket;
    delete udp_; udp_=nullptr;
}
void Forwarder::setLoggingEnabled(bool enabled) {
    if (loggingEnabled_ == enabled) return;
    loggingEnabled_ = enabled;
    sourceLogs_.clear();
    sourceSuppressed_ = suppressed_ = 0;
    lastLog_ = -1000;
}
void Forwarder::report(const QString &text) {
    if (!loggingEnabled_) return;
    const qint64 now=clock_.elapsed();
    if (now-lastLog_<1000) { ++suppressed_; return; }
    lastLog_=now;
    if (suppressed_) { emit message(QStringLiteral("%1 additional errors suppressed").arg(suppressed_)); suppressed_=0; }
    emit message(text);
}
void Forwarder::logSource(const QString &event, const QHostAddress &address, quint16 port) {
    if (!loggingEnabled_ || !cfg_.logSourceIp) return;
    if (sourceLogs_.size() >= SourceLogLimit) { ++sourceSuppressed_; return; }
    sourceLogs_.append(QStringLiteral("%1  %2 %3 source=%4").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"),cfg_.protocol,event,sourceEndpoint(address,port)));
}
QStringList Forwarder::takeSourceLogs() {
    QStringList result;
    if (!loggingEnabled_) return result;
    result.swap(sourceLogs_);
    if (sourceSuppressed_) {
        result.append(QStringLiteral("%1  %2 additional source events suppressed (logging limit)").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz")).arg(sourceSuppressed_));
        sourceSuppressed_=0;
    }
    return result;
}
bool Forwarder::isIgnored(const QHostAddress &source) {
    if (ignoredSubnets_.isEmpty()) return false;
    const auto it=filterCache_.constFind(source);
    if (it!=filterCache_.cend()) return it.value();
    const bool result=matchesIgnored(source);
    if (filterCache_.size()>=CacheLimit) filterCache_.clear();
    filterCache_.insert(source,result);
    return result;
}
bool Forwarder::matchesIgnored(const QHostAddress &source) const {
    // Dual-stack listeners can present an IPv4 client as an IPv4-mapped IPv6 address.
    QHostAddress ipv4;
    if (source.protocol()==QAbstractSocket::IPv6Protocol) {
        const auto raw=source.toIPv6Address();
        bool mapped=raw[10]==255 && raw[11]==255;
        for (int i=0;i<10;++i) mapped=mapped && raw[i]==0;
        if (mapped) ipv4=QHostAddress(source.toIPv4Address());
    }
    for (const auto &subnet:ignoredSubnets_) {
        if (source.protocol()==subnet.first.protocol() && source.isInSubnet(subnet)) return true;
        if (!ipv4.isNull() && subnet.first.protocol()==QAbstractSocket::IPv4Protocol && ipv4.isInSubnet(subnet)) return true;
    }
    return false;
}
void Forwarder::acceptTcp() {
    if (tcpQueued_) return;
    for (int i=0; i<TcpBatch && tcp_ && tcp_->hasPendingConnections(); ++i) {
        auto *client=tcp_->nextPendingConnection(); if (!client) break;
        const auto address=client->peerAddress(); const auto port=client->peerPort();
        if (isIgnored(address)) { ++ignored_; logSource(QStringLiteral("IGNORED"),address,port); client->abort(); client->deleteLater(); continue; }
        if (sessions_.size()>=cfg_.maxSessions) { ++dropped_; logSource(QStringLiteral("REJECTED (session limit)"),address,port); client->abort(); client->deleteLater(); continue; }
        logSource(QStringLiteral("ACCEPTED"),address,port);
        auto *s=new TcpSession(client,cfg_,this,[this](bool upload,quint64 n){ (upload?up_:down_)+=n; },
            [this,address,port](QString msg){
                ++dropped_;
                if (!loggingEnabled_) return;
                if (cfg_.logSourceIp) msg+=QStringLiteral(" source=")+sourceEndpoint(address,port);
                report(msg);
            },[this,address,port](TcpSession *finished){
                sessions_.remove(finished); logSource(QStringLiteral("CLOSED"),address,port);
            });
        sessions_.insert(s);
    }
    if (tcp_ && tcp_->hasPendingConnections()) { tcpQueued_=true; QTimer::singleShot(0,tcp_,[this]{tcpQueued_=false; acceptTcp();}); }
}
void Forwarder::receiveUdp() {
    if (udpQueued_) return;
    for (int i=0; i<UdpBatch && udp_ && udp_->hasPendingDatagrams(); ++i) {
        const auto d=udp_->receiveDatagram(); if (!d.isValid()) { ++dropped_; break; }
        if (isIgnored(d.senderAddress())) { ++ignored_; logSource(QStringLiteral("IGNORED"),d.senderAddress(),quint16(d.senderPort())); continue; }
        const QString key=d.senderAddress().toString()+QLatin1Char('/')+QString::number(d.senderPort());
        if (!peers_.contains(key)) {
            if (peers_.size()>=cfg_.maxSessions) { ++dropped_; logSource(QStringLiteral("REJECTED (session limit)"),d.senderAddress(),quint16(d.senderPort())); continue; }
            auto *s=new QUdpSocket(this); s->setProxy(QNetworkProxy::NoProxy);
            const auto local=target_.protocol()==QAbstractSocket::IPv6Protocol ? QHostAddress::AnyIPv6 : QHostAddress::AnyIPv4;
            if (!s->bind(QHostAddress(local),0,QAbstractSocket::DontShareAddress)) {
                ++dropped_; logSource(QStringLiteral("FAILED (upstream bind)"),d.senderAddress(),quint16(d.senderPort()));
                report(s->errorString()); s->deleteLater(); continue;
            }
            peers_.insert(key,{s,d.senderAddress(),quint16(d.senderPort()),clock_.elapsed()});
            logSource(QStringLiteral("NEW SESSION"),d.senderAddress(),quint16(d.senderPort()));
            connect(s,&QUdpSocket::readyRead,this,[this,s,key]{receiveUdpReply(s,key);});
        }
        auto &peer=peers_[key]; peer.seen=clock_.elapsed();
        const qint64 n=peer.socket->writeDatagram(d.data(),target_,cfg_.targetPort);
        if (n>=0) up_+=quint64(n); else { ++dropped_; logSource(QStringLiteral("FAILED (send)"),peer.address,peer.port); }
    }
    if (udp_ && udp_->hasPendingDatagrams()) { udpQueued_=true; QTimer::singleShot(0,udp_,[this]{udpQueued_=false; receiveUdp();}); }
}
void Forwarder::receiveUdpReply(QUdpSocket *s,const QString &key) {
    const auto it=peers_.find(key);
    if (!udp_ || it==peers_.end() || it->socket!=s || it->queued) return;
    for (int i=0;i<UdpBatch && s->hasPendingDatagrams();++i) {
        const auto reply=s->receiveDatagram();
        if (!reply.isValid()) { ++dropped_; break; }
        if (reply.senderAddress()!=target_ || reply.senderPort()!=cfg_.targetPort) { ++dropped_; continue; }
        const qint64 n=udp_->writeDatagram(reply.data(),it->address,it->port);
        if (n>=0) { down_+=quint64(n); it->seen=clock_.elapsed(); } else { ++dropped_; logSource(QStringLiteral("FAILED (reply)"),it->address,it->port); }
    }
    if (s->hasPendingDatagrams()) {
        it->queued=true;
        QTimer::singleShot(0,s,[this,s,key]{
            auto peer=peers_.find(key);
            if(peer==peers_.end() || peer->socket!=s) return;
            peer->queued=false; receiveUdpReply(s,key);
        });
    }
}
void Forwarder::expireUdp() {
    const qint64 now=clock_.elapsed();
    for (auto it=peers_.begin(); it!=peers_.end();) {
        if (now-it->seen>=qint64(cfg_.udpTimeout)*1000) { logSource(QStringLiteral("EXPIRED"),it->address,it->port); it->socket->close(); it->socket->deleteLater(); it=peers_.erase(it); }
        else ++it;
    }
}
