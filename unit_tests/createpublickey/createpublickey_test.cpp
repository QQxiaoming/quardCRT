#include "createpublickey.h"

#include <QApplication>
#include <QComboBox>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/pem.h>

#ifdef Q_OS_WIN
#include <windows.h>
#include <aclapi.h>
#endif

namespace {

QByteArray readSshString(QDataStream &stream)
{
    quint32 length = 0;
    stream >> length;
    if(length > 16384) {
        return {};
    }
    QByteArray value(length, Qt::Uninitialized);
    if(stream.readRawData(value.data(), static_cast<int>(length)) != static_cast<int>(length)) {
        return {};
    }
    return value;
}

}

class CreatePublicKeyTest : public QObject
{
    Q_OBJECT

private slots:
    void createsPassphraseProtectedKeyPair()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        CreatePublicKey dialog;
        auto *keyType = dialog.findChild<QComboBox *>(QStringLiteral("comboBoxKeyType"));
        auto *keyLength = dialog.findChild<QSpinBox *>(QStringLiteral("spinBoxKeyLength"));
        auto *comment = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditComment"));
        auto *passphrase = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPassphrase"));
        auto *confirmPassphrase = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditConfirmPassphrase"));
        auto *privatePath = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPrivateKeyPath"));
        auto *publicPath = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPublicKeyPath"));
        auto *buttons = dialog.findChild<QDialogButtonBox *>(QStringLiteral("buttonBox"));
        QVERIFY(keyType);
        QVERIFY(keyLength);
        QVERIFY(comment);
        QVERIFY(passphrase);
        QVERIFY(confirmPassphrase);
        QVERIFY(privatePath);
        QVERIFY(publicPath);
        QVERIFY(buttons);

        QCOMPARE(keyType->count(), 1);
        QCOMPARE(keyType->currentData().toString(), QStringLiteral("rsa"));
        keyLength->setValue(2048);
        comment->setText(QStringLiteral("test key"));
        const QString privateFile = directory.filePath(QString::fromUtf8(u8"密钥/id_rsa"));
        const QString publicFile = directory.filePath(QString::fromUtf8(u8"公钥/id_rsa.pub"));
        privatePath->setText(privateFile);
        publicPath->setText(publicFile);
        passphrase->setText(QStringLiteral("test-only-passphrase"));
        confirmPassphrase->setText(passphrase->text());

        QTimer messageBoxCloser;
        messageBoxCloser.setInterval(10);
        connect(&messageBoxCloser, &QTimer::timeout, this, []() {
            if(auto *messageBox = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                messageBox->accept();
            }
        });
        messageBoxCloser.start();
        const bool pathWasSet = qEnvironmentVariableIsSet("PATH");
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", QByteArray());
        buttons->button(QDialogButtonBox::Ok)->click();
        if(pathWasSet) {
            qputenv("PATH", oldPath);
        } else {
            qunsetenv("PATH");
        }
        messageBoxCloser.stop();

        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(QFileInfo::exists(privateFile));
        QVERIFY(QFileInfo::exists(publicFile));
#ifdef Q_OS_UNIX
        const QFile::Permissions groupOrOtherPermissions =
            QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup
            | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        QVERIFY(!(QFileInfo(privateFile).permissions() & groupOrOtherPermissions));
#endif
#ifdef Q_OS_WIN
        PACL acl = nullptr;
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        std::wstring nativePath = QDir::toNativeSeparators(privateFile).toStdWString();
        const DWORD aclResult = GetNamedSecurityInfoW(nativePath.data(), SE_FILE_OBJECT,
                                                       DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                                       &acl, nullptr, &descriptor);
        QCOMPARE(aclResult, DWORD(ERROR_SUCCESS));
        QVERIFY(acl);
        BYTE world[SECURITY_MAX_SID_SIZE];
        BYTE users[SECURITY_MAX_SID_SIZE];
        DWORD worldSize = sizeof(world);
        DWORD usersSize = sizeof(users);
        QVERIFY(CreateWellKnownSid(WinWorldSid, nullptr, world, &worldSize));
        QVERIFY(CreateWellKnownSid(WinBuiltinUsersSid, nullptr, users, &usersSize));
        for(DWORD i = 0; i < acl->AceCount; ++i) {
            void *rawAce = nullptr;
            QVERIFY(GetAce(acl, i, &rawAce));
            const auto *header = static_cast<ACE_HEADER *>(rawAce);
            if(header->AceType == ACCESS_ALLOWED_ACE_TYPE) {
                const auto *ace = static_cast<ACCESS_ALLOWED_ACE *>(rawAce);
                PSID sid = const_cast<DWORD *>(&ace->SidStart);
                QVERIFY(!EqualSid(sid, world));
                QVERIFY(!EqualSid(sid, users));
            }
        }
        LocalFree(descriptor);
#endif

        QFile privateKey(privateFile);
        QVERIFY(privateKey.open(QIODevice::ReadOnly));
        const QByteArray pem = privateKey.readAll();
        QVERIFY(pem.startsWith("-----BEGIN RSA PRIVATE KEY-----"));
        QVERIFY(pem.contains("DEK-Info: AES-256-CBC,"));
        BIO *bio = BIO_new_mem_buf(pem.constData(), static_cast<int>(pem.size()));
        QVERIFY(bio);
        QByteArray password = passphrase->text().toLocal8Bit();
        EVP_PKEY *key = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, password.data());
        BIO_free(bio);
        QVERIFY(key);
        QCOMPARE(EVP_PKEY_bits(key), 2048);
        BIGNUM *exponent = nullptr;
        BIGNUM *modulus = nullptr;
        QVERIFY(EVP_PKEY_get_bn_param(key, OSSL_PKEY_PARAM_RSA_E, &exponent) == 1);
        QVERIFY(EVP_PKEY_get_bn_param(key, OSSL_PKEY_PARAM_RSA_N, &modulus) == 1);
        QFile publicKey(publicFile);
        QVERIFY(publicKey.open(QIODevice::ReadOnly | QIODevice::Text));
        const QList<QByteArray> fields = publicKey.readAll().trimmed().split(' ');
        QCOMPARE(fields.size(), 4);
        QCOMPARE(fields.at(0), QByteArray("ssh-rsa"));
        QCOMPARE(fields.at(2), QByteArray("test"));
        QCOMPARE(fields.at(3), QByteArray("key"));
        const QByteArray publicBlob = QByteArray::fromBase64(fields.at(1));
        QDataStream stream(publicBlob);
        QCOMPARE(readSshString(stream), QByteArray("ssh-rsa"));
        const QByteArray publicExponent = readSshString(stream);
        const QByteArray publicModulus = readSshString(stream);
        BIGNUM *decodedExponent = BN_bin2bn(
            reinterpret_cast<const unsigned char *>(publicExponent.constData()),
            static_cast<int>(publicExponent.size()), nullptr);
        BIGNUM *decodedModulus = BN_bin2bn(
            reinterpret_cast<const unsigned char *>(publicModulus.constData()),
            static_cast<int>(publicModulus.size()), nullptr);
        QVERIFY(decodedExponent);
        QVERIFY(decodedModulus);
        QCOMPARE(BN_cmp(exponent, decodedExponent), 0);
        QCOMPARE(BN_cmp(modulus, decodedModulus), 0);
        QVERIFY(stream.atEnd());
        BN_free(decodedExponent);
        BN_free(decodedModulus);
        BN_free(exponent);
        BN_free(modulus);
        EVP_PKEY_free(key);
    }

    void refusesToOverwriteExistingKeyFiles()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString privateFile = directory.filePath(QStringLiteral("existing"));
        QFile existingFile(privateFile);
        QVERIFY(existingFile.open(QIODevice::WriteOnly));
        QCOMPARE(existingFile.write("keep"), qint64(4));
        existingFile.close();

        CreatePublicKey dialog;
        auto *privatePath = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPrivateKeyPath"));
        auto *publicPath = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPublicKeyPath"));
        auto *buttons = dialog.findChild<QDialogButtonBox *>(QStringLiteral("buttonBox"));
        QVERIFY(privatePath);
        QVERIFY(publicPath);
        QVERIFY(buttons);
        privatePath->setText(privateFile);
        publicPath->setText(privateFile + QStringLiteral(".pub"));

        QTimer messageBoxCloser;
        messageBoxCloser.setInterval(10);
        connect(&messageBoxCloser, &QTimer::timeout, this, []() {
            if(auto *messageBox = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                messageBox->accept();
            }
        });
        messageBoxCloser.start();
        buttons->button(QDialogButtonBox::Ok)->click();
        messageBoxCloser.stop();

        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(existingFile.open(QIODevice::ReadOnly));
        QCOMPARE(existingFile.readAll(), QByteArray("keep"));
        QVERIFY(!QFileInfo::exists(privateFile + QStringLiteral(".pub")));
    }

    void createsUnencryptedKey()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        CreatePublicKey dialog;
        auto *privatePath = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPrivateKeyPath"));
        auto *publicPath = dialog.findChild<QLineEdit *>(QStringLiteral("lineEditPublicKeyPath"));
        auto *keyLength = dialog.findChild<QSpinBox *>(QStringLiteral("spinBoxKeyLength"));
        auto *buttons = dialog.findChild<QDialogButtonBox *>(QStringLiteral("buttonBox"));
        QVERIFY(privatePath);
        QVERIFY(publicPath);
        QVERIFY(keyLength);
        QVERIFY(buttons);
        keyLength->setValue(2048);
        privatePath->setText(directory.filePath(QStringLiteral("id_rsa")));
        publicPath->setText(directory.filePath(QStringLiteral("id_rsa.pub")));
        QTimer messageBoxCloser;
        messageBoxCloser.setInterval(10);
        connect(&messageBoxCloser, &QTimer::timeout, this, []() {
            if(auto *messageBox = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                messageBox->accept();
            }
        });
        messageBoxCloser.start();
        buttons->button(QDialogButtonBox::Ok)->click();
        messageBoxCloser.stop();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QFile privateKey(privatePath->text());
        QVERIFY(privateKey.open(QIODevice::ReadOnly));
        const QByteArray pem = privateKey.readAll();
        QVERIFY(pem.startsWith("-----BEGIN RSA PRIVATE KEY-----"));
        QVERIFY(!pem.contains("ENCRYPTED"));
        BIO *bio = BIO_new_mem_buf(pem.constData(), static_cast<int>(pem.size()));
        QVERIFY(bio);
        EVP_PKEY *key = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
        BIO_free(bio);
        QVERIFY(key);
        EVP_PKEY_free(key);
    }
};

QTEST_MAIN(CreatePublicKeyTest)

#include "createpublickey_test.moc"
