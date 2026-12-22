#pragma once

#include "net/PacketCipher.h"

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QStringList>

class QNetworkInformation;
class QTimer;
class QUdpSocket;

class PeerRelay : public QObject
{
    Q_OBJECT

public:
    explicit PeerRelay(quint16 port, QObject* parent = nullptr);

    void setActive(bool active);
    bool isActive() const;
    void setKey(const QString& key);
    void apply(quint16 port, const QString& key);
    void sendClip(const QString& text);
    QStringList peers() const;
    void sendPingTo(const QString& host);

signals:
    void clipReceived(const QString& text);
    void deactivated();
    void peersChanged(const QStringList& peers);

private:
    struct Peer
    {
        QHostAddress address;
        quint16 port = 0;
        int failures = 0;
        QTimer* timer = nullptr;
    };

    void stop();
    void clearPeers();
    bool bindSocket();
    void sendPing() const;
    void sendClipTo(const QString& key);
    void onDatagram();
    void onAckTimeout(const QString& key);
    void onReachabilityChanged();
    void addPeer(const QHostAddress& address, quint16 port);
    void removePeer(const QString& key);
    void noteAck(const QHostAddress& address, quint16 port);
    bool isSelf(const QHostAddress& address) const;
    void sendRaw(const QHostAddress& address, quint16 port, const QByteArray& packet) const;
    QByteArray clipPacket() const;

    quint16 port_;
    QString key_;
    PacketCipher cipher_;
    bool active_ = false;
    bool networkUp_ = false;
    QByteArray pendingClip_;
    QUdpSocket* socket_ = nullptr;
    QNetworkInformation* network_ = nullptr;
    QHash<QString, Peer> peers_;
};
