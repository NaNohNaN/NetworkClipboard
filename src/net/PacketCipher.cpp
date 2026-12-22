#include "PacketCipher.h"

#include <cstring>

#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>

namespace
{

    constexpr int kNonceSize = 12;
    constexpr int kTagSize = 16;
    constexpr char kMarker = 'E';

    QByteArray deriveKey(const QByteArray &secret)
    {
        EVP_KDF *kdf = EVP_KDF_fetch(nullptr, "HKDF", nullptr);
        if (!kdf)
        {
            return {};
        }
        EVP_KDF_CTX *ctx = EVP_KDF_CTX_new(kdf);
        EVP_KDF_free(kdf);
        if (!ctx)
        {
            return {};
        }

        char digest[] = "SHA256";
        char salt[] = "NetworkClipboard.v1";
        char info[] = "aes-256-gcm";
        QByteArray material = secret;
        OSSL_PARAM params[] = {
            OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, digest, 0),
            OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_KEY, material.data(), static_cast<size_t>(material.size())),
            OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, salt, sizeof(salt) - 1),
            OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_INFO, info, sizeof(info) - 1),
            OSSL_PARAM_construct_end(),
        };

        QByteArray key(32, 0);
        const int ok = EVP_KDF_derive(ctx, reinterpret_cast<unsigned char *>(key.data()), static_cast<size_t>(key.size()), params);
        EVP_KDF_CTX_free(ctx);
        if (ok != 1)
        {
            return {};
        }
        return key;
    }

}

void PacketCipher::setPassphrase(const QString &text)
{
    key_.fill('\0');
    key_.clear();
    armed_ = !text.isEmpty();
    enabled_ = false;
    if (!armed_)
    {
        return;
    }
    key_ = deriveKey(text.toUtf8());
    enabled_ = key_.size() == 32;
    if (!enabled_)
    {
        key_.clear();
    }
}

QByteArray PacketCipher::seal(const QByteArray &packet) const
{
    if (!armed_)
    {
        return packet;
    }
    if (!enabled_)
    {
        return {};
    }
    const QByteArray sealed = sealWithKey(key_, packet);
    if (sealed.isEmpty())
    {
        return {};
    }
    QByteArray out;
    out.reserve(1 + sealed.size());
    out.append(kMarker);
    out.append(sealed);
    return out;
}

QByteArray PacketCipher::open(const QByteArray &packet) const
{
    printf("armed %d enabled %d\n", armed_, enabled_);
    if (!armed_)
    {
        if (packet.isEmpty() || packet.at(0) == kMarker)
        {
            return {};
        }
        return packet;
    }
    if (!enabled_ || packet.size() < 1 + kNonceSize + kTagSize || packet.at(0) != kMarker)
    {
        return {};
    }
    return openWithKey(key_, packet.mid(1));
}

QString PacketCipher::randomPassphrase()
{
    static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    constexpr int alphabetSize = 62;
    QString out;
    out.reserve(32);
    while (out.size() < 32)
    {
        unsigned char byte = 0;
        if (RAND_bytes(&byte, 1) != 1)
        {
            break;
        }
        if (byte >= static_cast<unsigned char>(alphabetSize * 4))
        {
            continue;
        }
        out.append(QLatin1Char(alphabet[byte % alphabetSize]));
    }
    return out;
}

QByteArray PacketCipher::sealWithKey(const QByteArray &key, const QByteArray &plain)
{
    if (key.size() != 32)
    {
        return {};
    }
    unsigned char nonce[kNonceSize];
    if (RAND_bytes(nonce, kNonceSize) != 1)
    {
        return {};
    }

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
    {
        return {};
    }
    QByteArray cipher(plain.size(), 0);
    unsigned char tag[kTagSize];
    int written = 0;
    int finalWritten = 0;
    unsigned char *cipherOut = plain.isEmpty() ? nullptr : reinterpret_cast<unsigned char *>(cipher.data());
    const unsigned char *plainIn = plain.isEmpty() ? nullptr : reinterpret_cast<const unsigned char *>(plain.constData());
    const bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kNonceSize, nullptr) == 1 && EVP_EncryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()), nonce) == 1 && EVP_EncryptUpdate(ctx, cipherOut, &written, plainIn, plain.size()) == 1 && EVP_EncryptFinal_ex(ctx, cipherOut == nullptr ? nullptr : cipherOut + written, &finalWritten) == 1 && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTagSize, tag) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok)
    {
        return {};
    }
    cipher.resize(written + finalWritten);

    QByteArray out;
    out.reserve(kNonceSize + cipher.size() + kTagSize);
    out.append(reinterpret_cast<const char *>(nonce), kNonceSize);
    out.append(cipher);
    out.append(reinterpret_cast<const char *>(tag), kTagSize);
    return out;
}

QByteArray PacketCipher::openWithKey(const QByteArray &key, const QByteArray &sealed)
{
    if (key.size() != 32 || sealed.size() < kNonceSize + kTagSize)
    {
        return {};
    }
    const int cipherSize = sealed.size() - kNonceSize - kTagSize;
    const unsigned char *nonce = reinterpret_cast<const unsigned char *>(sealed.constData());
    const unsigned char *cipherText = nonce + kNonceSize;
    unsigned char tag[kTagSize];
    memcpy(tag, cipherText + cipherSize, kTagSize);

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
    {
        return {};
    }
    QByteArray plain(cipherSize, 0);
    int written = 0;
    int finalWritten = 0;
    unsigned char *plainOut = cipherSize == 0 ? nullptr : reinterpret_cast<unsigned char *>(plain.data());
    const unsigned char *cipherIn = cipherSize == 0 ? nullptr : cipherText;
    const bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kNonceSize, nullptr) == 1 && EVP_DecryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()), nonce) == 1 && EVP_DecryptUpdate(ctx, plainOut, &written, cipherIn, cipherSize) == 1 && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTagSize, tag) == 1 && EVP_DecryptFinal_ex(ctx, plainOut == nullptr ? nullptr : plainOut + written, &finalWritten) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok)
    {
        return {};
    }
    plain.resize(written + finalWritten);
    return plain;
}
