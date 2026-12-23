#pragma once

#include <QByteArray>
#include <QString>

class SecretStore
{
public:
    static bool protect(const QString& plain, QByteArray* blob);
    static bool unprotect(const QByteArray& blob, QString* plain);
};
