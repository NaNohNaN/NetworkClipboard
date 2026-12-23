#include "Settings.h"

#include "SecretStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>

QString Settings::filePath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("Settings"));
}

bool Settings::load()
{
    port = kDefaultPort;
    key.clear();
    const QString path = filePath();
    if (!QFile::exists(path))
    {
        return save();
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return false;
    }

    QByteArray keyBlob;
    bool hasKey = false;
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (QString line : lines)
    {
        line = line.trimmed();
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
        {
            continue;
        }
        const QString name = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        if (name == QLatin1String("port"))
        {
            bool ok = false;
            const int parsed = value.toInt(&ok);
            if (ok && parsed > 0 && parsed <= 65535)
            {
                port = static_cast<quint16>(parsed);
            }
        }
        else if (name == QLatin1String("key"))
        {
            hasKey = true;
            keyBlob = QByteArray::fromBase64(value.toLatin1());
        }
    }

    if (!hasKey || keyBlob.isEmpty())
    {
        return true;
    }
    QString decoded;
    if (!SecretStore::unprotect(keyBlob, &decoded))
    {
        key.clear();
        return true;
    }
    key = decoded;
    return true;
}

bool Settings::save() const
{
    QByteArray blob;
    if (!SecretStore::protect(key, &blob))
    {
        return false;
    }

    QSaveFile file(filePath());
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    const QByteArray body = QByteArray("port=") + QByteArray::number(port) + "\nkey=" + blob.toBase64() + "\n";
    if (file.write(body) != body.size())
    {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}
