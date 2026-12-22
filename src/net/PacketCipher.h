#pragma once

#include <QByteArray>
#include <QString>

class PacketCipher
{
public:
    void setPassphrase(const QString& text);

    QByteArray seal(const QByteArray& packet) const;
    QByteArray open(const QByteArray& packet) const;

    static QString randomPassphrase();
    static QByteArray sealWithKey(const QByteArray& key, const QByteArray& plain);
    static QByteArray openWithKey(const QByteArray& key, const QByteArray& sealed);

private:
    QByteArray key_;
    bool armed_ = false;
    bool enabled_ = false;
};
