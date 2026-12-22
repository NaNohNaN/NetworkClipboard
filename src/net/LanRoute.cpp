#include "LanRoute.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QNetworkInterface>
#include <QString>

#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#elif defined(Q_OS_LINUX)
#include <QFile>
#elif defined(Q_OS_MACOS)
#include <QByteArray>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#endif

namespace
{

    struct Route
    {
        quint32 destination = 0;
        quint32 mask = 0;
        int prefix = 0;
        int metric = 0;
        int interfaceIndex = -1;
        QString interfaceName;
    };

    bool isTunnel(const QNetworkInterface &iface)
    {
        if (iface.type() == QNetworkInterface::Ppp || iface.type() == QNetworkInterface::Slip)
        {
            return true;
        }
        if (iface.flags() & QNetworkInterface::IsPointToPoint)
        {
            return true;
        }

        const QString text = (iface.name() + QLatin1Char(' ') + iface.humanReadableName()).toLower();
        static const char *const markers[] = {
            "vpn", "tun", "tap", "wg", "wireguard", "tailscale", "zerotier",
            "openvpn", "wintun", "nordlynx", "ppp", "utun", "ipsec"};
        for (const char *marker : markers)
        {
            if (text.contains(QLatin1String(marker)))
            {
                return true;
            }
        }
        return false;
    }

    int prefixLength(quint32 mask)
    {
        int bits = 0;
        while (mask & 0x80000000u)
        {
            ++bits;
            mask <<= 1;
        }
        return bits;
    }

    quint32 maskFromPrefix(int prefix)
    {
        if (prefix <= 0)
        {
            return 0;
        }
        if (prefix >= 32)
        {
            return 0xffffffffu;
        }
        return 0xffffffffu << (32 - prefix);
    }

#if defined(Q_OS_WIN)
    int bestInterfaceIndex(quint32 hostOrderIp)
    {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(hostOrderIp);
        DWORD index = 0;
        if (GetBestInterfaceEx(reinterpret_cast<SOCKADDR *>(&address), &index) != NO_ERROR)
        {
            return -1;
        }
        return static_cast<int>(index);
    }
#elif defined(Q_OS_LINUX)
    quint32 parseRouteAddress(const QByteArray &hex)
    {
        bool ok = false;
        const quint32 raw = hex.toUInt(&ok, 16);
        if (!ok)
        {
            return 0;
        }
        return ((raw & 0x000000ffu) << 24) | ((raw & 0x0000ff00u) << 8) | ((raw & 0x00ff0000u) >> 8) | ((raw & 0xff000000u) >> 24);
    }

    QList<Route> readRoutes()
    {
        QList<Route> routes;
        QFile file(QStringLiteral("/proc/net/route"));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            return routes;
        }

        file.readLine();
        while (!file.atEnd())
        {
            const QList<QByteArray> fields = file.readLine().simplified().split(' ');
            if (fields.size() < 8)
            {
                continue;
            }
            bool flagsOk = false;
            const int flags = fields.at(3).toInt(&flagsOk, 16);
            if (!flagsOk || (flags & 0x1) == 0)
            {
                continue;
            }

            Route route;
            route.interfaceName = QString::fromLatin1(fields.at(0));
            route.destination = parseRouteAddress(fields.at(1));
            route.mask = parseRouteAddress(fields.at(7));
            route.prefix = prefixLength(route.mask);
            route.metric = fields.at(6).toInt();
            routes.append(route);
        }
        return routes;
    }

    QString bestInterfaceName(quint32 hostOrderIp, const QList<Route> &routes)
    {
        const Route *best = nullptr;
        for (const Route &route : routes)
        {
            if ((hostOrderIp & route.mask) != (route.destination & route.mask))
            {
                continue;
            }
            if (!best || route.prefix > best->prefix || (route.prefix == best->prefix && route.metric < best->metric))
            {
                best = &route;
            }
        }
        return best ? best->interfaceName : QString();
    }
#elif defined(Q_OS_MACOS)
    int sockaddrSize(const sockaddr *address)
    {
        if (!address || address->sa_len == 0)
        {
            return static_cast<int>(sizeof(long));
        }
        return (address->sa_len + static_cast<int>(sizeof(long)) - 1) & ~(static_cast<int>(sizeof(long)) - 1);
    }

    quint32 sockaddrIpv4(const sockaddr *address)
    {
        if (!address || address->sa_family != AF_INET)
        {
            return 0;
        }
        const auto *ipv4 = reinterpret_cast<const sockaddr_in *>(address);
        return ntohl(ipv4->sin_addr.s_addr);
    }

    QList<Route> readRoutes()
    {
        QList<Route> routes;
        int mib[6] = {CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_DUMP, 0};
        size_t length = 0;
        if (sysctl(mib, 6, nullptr, &length, nullptr, 0) != 0 || length == 0)
        {
            return routes;
        }

        QByteArray buffer(static_cast<int>(length), 0);
        if (sysctl(mib, 6, buffer.data(), &length, nullptr, 0) != 0)
        {
            return routes;
        }

        const char *cursor = buffer.constData();
        const char *end = cursor + length;
        while (cursor + sizeof(rt_msghdr) <= end)
        {
            const auto *header = reinterpret_cast<const rt_msghdr *>(cursor);
            if (header->rtm_msglen == 0 || cursor + header->rtm_msglen > end)
            {
                break;
            }

            const sockaddr *addresses[RTAX_MAX] = {};
            const char *item = cursor + sizeof(rt_msghdr);
            for (int i = 0; i < RTAX_MAX; ++i)
            {
                if ((header->rtm_addrs & (1 << i)) == 0)
                {
                    continue;
                }
                const auto *address = reinterpret_cast<const sockaddr *>(item);
                addresses[i] = address;
                item += sockaddrSize(address);
            }

            if ((header->rtm_flags & RTF_UP) != 0 && addresses[RTAX_DST])
            {
                Route route;
                route.destination = sockaddrIpv4(addresses[RTAX_DST]);
                route.mask = addresses[RTAX_NETMASK] ? sockaddrIpv4(addresses[RTAX_NETMASK]) : 0;
                if (!addresses[RTAX_NETMASK] && route.destination == 0)
                {
                    route.mask = 0;
                }
                else if (!addresses[RTAX_NETMASK])
                {
                    route.mask = 0xffffffffu;
                }
                route.prefix = prefixLength(route.mask);
                route.interfaceIndex = header->rtm_index;
                routes.append(route);
            }

            cursor += header->rtm_msglen;
        }
        return routes;
    }

    int bestInterfaceIndex(quint32 hostOrderIp, const QList<Route> &routes)
    {
        const Route *best = nullptr;
        for (const Route &route : routes)
        {
            if ((hostOrderIp & route.mask) != (route.destination & route.mask))
            {
                continue;
            }
            if (!best || route.prefix > best->prefix)
            {
                best = &route;
            }
        }
        return best ? best->interfaceIndex : -1;
    }
#endif

    quint32 probeAddress(const QNetworkAddressEntry &entry)
    {
        const QHostAddress broadcast = entry.broadcast();
        if (!broadcast.isNull() && broadcast.protocol() == QAbstractSocket::IPv4Protocol)
        {
            return broadcast.toIPv4Address();
        }

        const quint32 ip = entry.ip().toIPv4Address();
        const int prefix = entry.prefixLength();
        const quint32 mask = maskFromPrefix(prefix > 0 ? prefix : 24);
        const quint32 network = ip & mask;
        const quint32 candidate = network | 1u;
        return candidate == ip ? (network | 2u) : candidate;
    }

} // namespace

bool LanRoute::localSubnetCaptured()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    const QList<Route> routes = readRoutes();
    if (routes.isEmpty())
    {
        return false;
    }
#endif

    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces())
    {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning))
        {
            continue;
        }
        if ((flags & QNetworkInterface::IsLoopBack) || isTunnel(iface))
        {
            continue;
        }

        for (const QNetworkAddressEntry &entry : iface.addressEntries())
        {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol || entry.broadcast().isNull())
            {
                continue;
            }
            if (entry.ip().isLinkLocal())
            {
                continue;
            }

            const quint32 probe = probeAddress(entry);
#if defined(Q_OS_WIN)
            const int best = bestInterfaceIndex(probe);
            if (best > 0 && iface.index() > 0 && best != iface.index())
            {
                return true;
            }
#elif defined(Q_OS_LINUX)
            const QString best = bestInterfaceName(probe, routes);
            if (!best.isEmpty() && best != iface.name())
            {
                return true;
            }
#elif defined(Q_OS_MACOS)
            const int best = bestInterfaceIndex(probe, routes);
            if (best > 0 && iface.index() > 0 && best != iface.index())
            {
                return true;
            }
#endif
        }
    }
    return false;
}
