#include "SecretStore.h"

#include "net/PacketCipher.h"

#include <QString>

#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincrypt.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <openssl/rand.h>
#elif defined(Q_OS_LINUX)
#include <libsecret/secret.h>
#include <openssl/rand.h>
#endif

namespace
{

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)

QByteArray masterKey()
{
#if defined(Q_OS_MACOS)
    CFMutableDictionaryRef query = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrService, CFSTR("NetworkClipboard"));
    CFDictionarySetValue(query, kSecAttrAccount, CFSTR("settings"));
    CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef result = nullptr;
    const OSStatus found = SecItemCopyMatching(query, &result);
    CFRelease(query);
    if (found == errSecSuccess && result)
    {
        const CFDataRef data = static_cast<CFDataRef>(result);
        QByteArray key(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), static_cast<int>(CFDataGetLength(data)));
        CFRelease(result);
        if (key.size() == 32)
        {
            return key;
        }
    }

    unsigned char bytes[32];
    if (RAND_bytes(bytes, 32) != 1)
    {
        return {};
    }
    CFDataRef secret = CFDataCreate(kCFAllocatorDefault, bytes, 32);
    CFMutableDictionaryRef add = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(add, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(add, kSecAttrService, CFSTR("NetworkClipboard"));
    CFDictionarySetValue(add, kSecAttrAccount, CFSTR("settings"));
    CFDictionarySetValue(add, kSecValueData, secret);
    CFDictionarySetValue(add, kSecAttrAccessible, kSecAttrAccessibleAfterFirstUnlock);
    const OSStatus added = SecItemAdd(add, nullptr);
    CFRelease(secret);
    CFRelease(add);
    if (added != errSecSuccess)
    {
        return {};
    }
    return QByteArray(reinterpret_cast<const char*>(bytes), 32);
#elif defined(Q_OS_LINUX)
    static const SecretSchema schema = {
        "com.networkclipboard.SettingsKey",
        SECRET_SCHEMA_NONE,
        {
            {"application", SECRET_SCHEMA_ATTRIBUTE_STRING},
            {"NULL", static_cast<SecretSchemaAttributeType>(0)},
        },
    };

    GError* error = nullptr;
    gchar* stored = secret_password_lookup_sync(&schema, nullptr, &error, "application", "NetworkClipboard", nullptr);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }
    if (stored)
    {
        const QByteArray key = QByteArray::fromBase64(QByteArray(stored));
        g_free(stored);
        if (key.size() == 32)
        {
            return key;
        }
    }

    unsigned char bytes[32];
    if (RAND_bytes(bytes, 32) != 1)
    {
        return {};
    }
    const QByteArray key(reinterpret_cast<const char*>(bytes), 32);
    const QByteArray encoded = key.toBase64();
    const bool saved = secret_password_store_sync(&schema, SECRET_COLLECTION_DEFAULT, "NetworkClipboard", encoded.constData(), nullptr, &error, "application", "NetworkClipboard", nullptr);
    if (error)
    {
        g_error_free(error);
    }
    if (!saved)
    {
        return {};
    }
    return key;
#endif
}

bool protectWithMaster(const QByteArray& plain, QByteArray* blob)
{
    const QByteArray key = masterKey();
    if (key.size() != 32)
    {
        return false;
    }
    const QByteArray sealed = PacketCipher::sealWithKey(key, plain);
    if (sealed.isEmpty() && !plain.isEmpty())
    {
        return false;
    }
    *blob = sealed;
    return true;
}

bool unprotectWithMaster(const QByteArray& blob, QByteArray* plain)
{
    const QByteArray key = masterKey();
    if (key.size() != 32)
    {
        return false;
    }
    const QByteArray opened = PacketCipher::openWithKey(key, blob);
    if (opened.isEmpty() && !blob.isEmpty())
    {
        return false;
    }
    *plain = opened;
    return true;
}

#endif

}

bool SecretStore::protect(const QString& plain, QByteArray* blob)
{
    if (plain.isEmpty())
    {
        blob->clear();
        return true;
    }
    const QByteArray bytes = plain.toUtf8();
#if defined(Q_OS_WIN)
    DATA_BLOB input;
    input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(bytes.constData()));
    input.cbData = static_cast<DWORD>(bytes.size());
    DATA_BLOB output;
    if (!CryptProtectData(&input, L"NetworkClipboard", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
    {
        return false;
    }
    *blob = QByteArray(reinterpret_cast<const char*>(output.pbData), static_cast<int>(output.cbData));
    LocalFree(output.pbData);
    return true;
#elif defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    return protectWithMaster(bytes, blob);
#else
    Q_UNUSED(bytes);
    return false;
#endif
}

bool SecretStore::unprotect(const QByteArray& blob, QString* plain)
{
    if (blob.isEmpty())
    {
        plain->clear();
        return true;
    }
#if defined(Q_OS_WIN)
    DATA_BLOB input;
    input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(blob.constData()));
    input.cbData = static_cast<DWORD>(blob.size());
    DATA_BLOB output;
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
    {
        return false;
    }
    *plain = QString::fromUtf8(reinterpret_cast<const char*>(output.pbData), static_cast<int>(output.cbData));
    LocalFree(output.pbData);
    return true;
#elif defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    QByteArray bytes;
    if (!unprotectWithMaster(blob, &bytes))
    {
        return false;
    }
    *plain = QString::fromUtf8(bytes);
    return true;
#else
    Q_UNUSED(plain);
    return false;
#endif
}
