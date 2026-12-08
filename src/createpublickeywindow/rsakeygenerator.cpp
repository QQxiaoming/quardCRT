#include "rsakeygenerator.h"

#include <QDir>
#include <QFile>
#include <QtEndian>
#include <memory>

#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#ifdef Q_OS_WIN
#include <windows.h>
#include <aclapi.h>
#endif

namespace {

template<typename T, void (*Deleter)(T *)>
using OpenSslPtr = std::unique_ptr<T, decltype(Deleter)>;

QString opensslError()
{
    const unsigned long code = ERR_get_error();
    if(!code) {
        return QStringLiteral("OpenSSL operation failed");
    }
    char buffer[256];
    ERR_error_string_n(code, buffer, sizeof(buffer));
    return QString::fromLatin1(buffer);
}

void appendString(QByteArray &buffer, const QByteArray &value)
{
    const quint32 length = qToBigEndian(static_cast<quint32>(value.size()));
    buffer.append(reinterpret_cast<const char *>(&length), sizeof(length));
    buffer.append(value);
}

QByteArray mpint(const BIGNUM *number)
{
    QByteArray bytes(BN_num_bytes(number), Qt::Uninitialized);
    BN_bn2bin(number, reinterpret_cast<unsigned char *>(bytes.data()));
    if(!bytes.isEmpty() && (static_cast<unsigned char>(bytes.at(0)) & 0x80)) {
        bytes.prepend('\0');
    }
    return bytes;
}

bool writeFile(const QString &path, const QByteArray &data, QFile::Permissions permissions,
               QString *error)
{
    QFile file(path);
#ifdef Q_OS_WIN
    // Inherit the protected temporary directory's ACL instead of synthesizing a POSIX-style ACL.
    Q_UNUSED(permissions);
    const bool opened = file.open(QIODevice::WriteOnly | QIODevice::NewOnly);
#else
    const bool opened = file.open(QIODevice::WriteOnly | QIODevice::NewOnly, permissions);
#endif
    if(!opened
       || file.write(data) != data.size() || !file.flush()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

}

bool RsaKeyGenerator::protectDirectory(const QString &path, QString *error)
{
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if(!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        *error = QStringLiteral("OpenProcessToken: Windows error %1").arg(GetLastError());
        return false;
    }
    DWORD tokenSize = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &tokenSize);
    QByteArray tokenData(static_cast<qsizetype>(tokenSize), Qt::Uninitialized);
    const bool gotUser = tokenSize > 0
        && GetTokenInformation(token, TokenUser, tokenData.data(), tokenSize, &tokenSize);
    const DWORD tokenError = gotUser ? ERROR_SUCCESS : GetLastError();
    CloseHandle(token);
    if(!gotUser) {
        *error = QStringLiteral("GetTokenInformation: Windows error %1").arg(tokenError);
        return false;
    }

    BYTE systemSid[SECURITY_MAX_SID_SIZE];
    BYTE administratorsSid[SECURITY_MAX_SID_SIZE];
    DWORD systemSize = sizeof(systemSid);
    DWORD administratorsSize = sizeof(administratorsSid);
    if(!CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSid, &systemSize)
       || !CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, administratorsSid, &administratorsSize)) {
        *error = QStringLiteral("CreateWellKnownSid: Windows error %1").arg(GetLastError());
        return false;
    }

    PSID sids[] = {reinterpret_cast<TOKEN_USER *>(tokenData.data())->User.Sid,
                   systemSid, administratorsSid};
    EXPLICIT_ACCESSW entries[3] = {};
    for(int i = 0; i < 3; ++i) {
        entries[i].grfAccessPermissions = FILE_ALL_ACCESS;
        entries[i].grfAccessMode = SET_ACCESS;
        entries[i].grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        BuildTrusteeWithSidW(&entries[i].Trustee, sids[i]);
    }
    PACL acl = nullptr;
    DWORD result = SetEntriesInAclW(3, entries, nullptr, &acl);
    if(result == ERROR_SUCCESS) {
        std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
        result = SetNamedSecurityInfoW(nativePath.data(), SE_FILE_OBJECT,
                                       DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                       nullptr, nullptr, acl, nullptr);
    }
    if(acl) {
        LocalFree(acl);
    }
    if(result != ERROR_SUCCESS) {
        *error = QStringLiteral("SetNamedSecurityInfo: Windows error %1").arg(result);
        return false;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(error);
#endif
    return true;
}

bool RsaKeyGenerator::movePrivateKey(const QString &source, const QString &destination,
                                     QString *error)
{
#ifdef Q_OS_WIN
    if(!MoveFileExW(reinterpret_cast<LPCWSTR>(source.utf16()),
                    reinterpret_cast<LPCWSTR>(destination.utf16()), 0)) {
        *error = QStringLiteral("MoveFileEx: Windows error %1").arg(GetLastError());
        return false;
    }
    return true;
#else
    QFile file(source);
    if(!file.rename(destination)) {
        *error = file.errorString();
        return false;
    }
    return true;
#endif
}

bool RsaKeyGenerator::generate(int bits, const QString &comment, const QString &passphrase,
                               const QString &privatePath, const QString &publicPath,
                               QString *error)
{
    ERR_clear_error();
    OpenSslPtr<EVP_PKEY_CTX, EVP_PKEY_CTX_free> context(
        EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY *rawKey = nullptr;
    if(!context || EVP_PKEY_keygen_init(context.get()) <= 0
       || EVP_PKEY_CTX_set_rsa_keygen_bits(context.get(), bits) <= 0
       || EVP_PKEY_keygen(context.get(), &rawKey) <= 0) {
        *error = opensslError();
        return false;
    }
    OpenSslPtr<EVP_PKEY, EVP_PKEY_free> key(rawKey, EVP_PKEY_free);

    BIGNUM *rawExponent = nullptr;
    BIGNUM *rawModulus = nullptr;
    const bool gotExponent = EVP_PKEY_get_bn_param(key.get(), OSSL_PKEY_PARAM_RSA_E, &rawExponent) == 1;
    OpenSslPtr<BIGNUM, BN_free> exponent(rawExponent, BN_free);
    const bool gotModulus = EVP_PKEY_get_bn_param(key.get(), OSSL_PKEY_PARAM_RSA_N, &rawModulus) == 1;
    OpenSslPtr<BIGNUM, BN_free> modulus(rawModulus, BN_free);
    if(!gotExponent || !gotModulus) {
        *error = opensslError();
        return false;
    }

    QByteArray blob;
    appendString(blob, QByteArrayLiteral("ssh-rsa"));
    appendString(blob, mpint(exponent.get()));
    appendString(blob, mpint(modulus.get()));
    QByteArray publicKey = QByteArrayLiteral("ssh-rsa ") + blob.toBase64();
    if(!comment.isEmpty()) {
        publicKey += ' ' + comment.toUtf8();
    }
    publicKey += '\n';

    OpenSslPtr<BIO, BIO_free_all> privateBio(BIO_new(BIO_s_secmem()), BIO_free_all);
    QByteArray password = passphrase.toLocal8Bit();
    const EVP_CIPHER *cipher = password.isEmpty() ? nullptr : EVP_aes_256_cbc();
    const int written = privateBio
        ? PEM_write_bio_PrivateKey_traditional(privateBio.get(), key.get(), cipher,
              reinterpret_cast<const unsigned char *>(password.constData()),
              static_cast<int>(password.size()), nullptr, nullptr)
        : 0;
    OPENSSL_cleanse(password.data(), static_cast<size_t>(password.size()));
    if(written != 1) {
        *error = opensslError();
        return false;
    }

    char *pemData = nullptr;
    const long pemLength = BIO_get_mem_data(privateBio.get(), &pemData);
    if(pemLength <= 0) {
        *error = opensslError();
        return false;
    }
    QByteArray privateKey(pemData, static_cast<qsizetype>(pemLength));
    const bool privateWritten = writeFile(privatePath, privateKey,
                                           QFile::ReadOwner | QFile::WriteOwner, error);
    OPENSSL_cleanse(privateKey.data(), static_cast<size_t>(privateKey.size()));
    if(!privateWritten) {
        return false;
    }
    return writeFile(publicPath, publicKey,
                     QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther,
                     error);
}
