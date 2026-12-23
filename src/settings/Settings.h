#pragma once

#include <QString>

class Settings
{
public:
    static constexpr quint16 kDefaultPort = 5001;

    quint16 port = kDefaultPort;
    QString key;

    bool load();
    bool save() const;

    static QString filePath();
};
