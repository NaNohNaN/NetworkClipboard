#include "PeerRelay.h"

#include <QNetworkInformation>
#include <QNetworkInterface>
#include <QTimer>
#include <QUdpSocket>
#include <cstdio>

namespace
{

    enum class Message : char
    {
        Ping = 'P',
        Pong = 'O',
        Clip = 'C',
        Accept = 'A',
    };

    constexpr int kAckWaitMs = 1000;
    constexpr int kMaxDatagram = 60000;

    QByteArray messagePacket(Message message)
    {
        return QByteArray(1, static_cast<char>(message));
    }

    QString peerKey(const QHostAddress &address, quint16 port)
    {
        QHostAddress normalized = address;
        if (address.protocol() == QAbstractSocket::IPv6Protocol)
        {
            bool ok = false;
            const quint32 ipv4 = address.toIPv4Address(&ok);
            if (ok)
            {
                normalized = QHostAddress(ipv4);
            }
        }
        return normalized.toString() + QLatin1Char(':') + QString::number(port);
    }

    bool reachabilityUp(QNetworkInformation::Reachability reachability)
    {
        return reachability == QNetworkInformation::Reachability::Local || reachability == QNetworkInformation::Reachability::Site || reachability == QNetworkInformation::Reachability::Online;
    }

} // namespace

PeerRelay::PeerRelay(quint16 port, QObject *parent)
    : QObject(parent), port_(port), socket_(new QUdpSocket(this))
{
    connect(socket_, &QUdpSocket::readyRead, this, &PeerRelay::onDatagram);

    if (QNetworkInformation::loadDefaultBackend())
    {
        network_ = QNetworkInformation::instance();
        networkUp_ = reachabilityUp(network_->reachability());
        connect(network_, &QNetworkInformation::reachabilityChanged,
                this, &PeerRelay::onReachabilityChanged);
    }
}

void PeerRelay::setActive(bool active)
{
    if (active_ == active)
    {
        return;
    }
    if (!active)
    {
        active_ = false;
        stop();
        return;
    }

    active_ = true;
    if (!bindSocket())
    {
        active_ = false;
        stop();
        emit deactivated();
        return;
    }
    sendPing();
}

bool PeerRelay::isActive() const
{
    return active_;
}

void PeerRelay::sendClip(const QString &text)
{
    if (!active_)
    {
        return;
    }
    pendingClip_ = text.toUtf8();
    const QByteArray packet = cipher_.seal(clipPacket());
    if (packet.isEmpty() || packet.size() > kMaxDatagram)
    {
        return;
    }
    const auto keys = peers_.keys();
    for (const QString &key : keys)
    {
        sendClipTo(key);
    }
}

void PeerRelay::setKey(const QString &key)
{
    key_ = key;
    cipher_.setPassphrase(key);
}

void PeerRelay::apply(quint16 port, const QString &key)
{
    const bool portChanged = port != port_;
    const bool keyChanged = key != key_;
    port_ = port;
    setKey(key);
    if (!active_ || (!portChanged && !keyChanged))
    {
        return;
    }
    clearPeers();
    if (portChanged)
    {
        socket_->close();
        if (!bindSocket())
        {
            active_ = false;
            stop();
            emit deactivated();
            return;
        }
    }
    sendPing();
}

void PeerRelay::stop()
{
    clearPeers();
    pendingClip_.clear();
    socket_->close();
}

void PeerRelay::clearPeers()
{
    const auto keys = peers_.keys();
    for (const QString &key : keys)
    {
        removePeer(key);
    }
}

bool PeerRelay::bindSocket()
{
    if (socket_->state() == QAbstractSocket::BoundState)
    {
        return true;
    }
    return socket_->bind(QHostAddress::AnyIPv4, port_,
                         QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
}

void PeerRelay::sendPing() const
{
    const QByteArray packet = messagePacket(Message::Ping);
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces())
    {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning))
        {
            continue;
        }
        if (flags & QNetworkInterface::IsLoopBack)
        {
            continue;
        }
        for (const QNetworkAddressEntry &entry : iface.addressEntries())
        {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
            {
                continue;
            }
            const QHostAddress broadcast = entry.broadcast();
            if (!broadcast.isNull())
            {
                sendRaw(broadcast, port_, packet);
            }
        }
    }
}

void PeerRelay::sendClipTo(const QString &key)
{
    auto it = peers_.find(key);
    if (it == peers_.end())
    {
        return;
    }
    it->failures = 0;
    sendRaw(it->address, it->port, clipPacket());
    it->timer->start(kAckWaitMs);
}

void PeerRelay::onDatagram()
{
    while (socket_->hasPendingDatagrams())
    {
        QByteArray buffer;
        buffer.resize(static_cast<int>(socket_->pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        socket_->readDatagram(buffer.data(), buffer.size(), &sender, &senderPort);
        printf("Get packet\n");
        printf("IsSelf? %d\n", isSelf(sender));

        if (buffer.isEmpty() || senderPort == 0 || isSelf(sender))
        {
            continue;
        }

        const QByteArray packet = cipher_.open(buffer);
        if (packet.isEmpty())
        {
            continue;
        }

        const auto type = static_cast<Message>(packet.at(0));
        const QByteArray payload = packet.mid(1);
        printf("type %c\n", static_cast<char>(type));
        switch (type)
        {
        case Message::Ping:
            addPeer(sender, senderPort);
            sendRaw(sender, senderPort, messagePacket(Message::Pong));
            break;
        case Message::Pong:
            addPeer(sender, senderPort);
            break;
        case Message::Clip:
            addPeer(sender, senderPort);
            sendRaw(sender, senderPort, messagePacket(Message::Accept));
            emit clipReceived(QString::fromUtf8(payload));
            break;
        case Message::Accept:
            noteAck(sender, senderPort);
            break;
        default:
            break;
        }
    }
}

void PeerRelay::onAckTimeout(const QString &key)
{
    auto it = peers_.find(key);
    if (it == peers_.end())
    {
        return;
    }
    if (it->failures >= 1)
    {
        removePeer(key);
        return;
    }
    it->failures = 1;
    sendRaw(it->address, it->port, clipPacket());
    it->timer->start(kAckWaitMs);
}

void PeerRelay::onReachabilityChanged()
{
    const bool up = network_ && reachabilityUp(network_->reachability());
    const bool returned = up && !networkUp_;
    networkUp_ = up;
    if (!active_ || !returned)
    {
        return;
    }
    if (bindSocket())
    {
        sendPing();
    }
}

void PeerRelay::addPeer(const QHostAddress &address, quint16 port)
{
    const QString key = peerKey(address, port);
    if (peers_.contains(key))
    {
        return;
    }
    Peer peer;
    peer.address = address;
    peer.port = port;
    peer.timer = new QTimer(this);
    peer.timer->setSingleShot(true);
    connect(peer.timer, &QTimer::timeout, this, [this, key]
            { onAckTimeout(key); });
    peers_.insert(key, peer);
    emit peersChanged(peers());
}

void PeerRelay::removePeer(const QString &key)
{
    auto it = peers_.find(key);
    if (it == peers_.end())
    {
        return;
    }
    if (it->timer)
    {
        it->timer->stop();
        it->timer->deleteLater();
    }
    peers_.erase(it);
    emit peersChanged(peers());
}

QStringList PeerRelay::peers() const
{
    QStringList list = peers_.keys();
    list.sort();
    return list;
}

void PeerRelay::sendPingTo(const QString &host)
{
    if (!active_)
    {
        return;
    }
    const QString trimmed = host.trimmed();
    if (trimmed.isEmpty())
    {
        sendPing();
        return;
    }
    QHostAddress address;
    if (!address.setAddress(trimmed))
    {
        return;
    }
    sendRaw(address, port_, messagePacket(Message::Ping));
}

void PeerRelay::noteAck(const QHostAddress &address, quint16 port)
{
    auto it = peers_.find(peerKey(address, port));
    if (it == peers_.end())
    {
        return;
    }
    it->failures = 0;
    it->timer->stop();
}

bool PeerRelay::isSelf(const QHostAddress &address) const
{
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces())
    {
        for (const QNetworkAddressEntry &entry : iface.addressEntries())
        {
            if (entry.ip().isEqual(address, QHostAddress::TolerantConversion))
            {
                return true;
            }
        }
    }
    return false;
}

void PeerRelay::sendRaw(const QHostAddress &address, quint16 port, const QByteArray &packet) const
{
    const QByteArray sealed = cipher_.seal(packet);
    if (sealed.isEmpty())
    {
        return;
    }
    socket_->writeDatagram(sealed, address, port);
}

QByteArray PeerRelay::clipPacket() const
{
    QByteArray packet;
    packet.append(static_cast<char>(Message::Clip));
    packet.append(pendingClip_);
    return packet;
}
