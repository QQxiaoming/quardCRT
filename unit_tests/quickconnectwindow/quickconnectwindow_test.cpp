#include "quickconnectwindow.h"
#include "qfonticon.h"

#include <QComboBox>
#include <QLineEdit>
#include <QSignalSpy>
#include <QtTest>

Q_DECLARE_METATYPE(QuickConnectWindow::QuickConnectData)

class TestQuickConnectWindow : public QuickConnectWindow
{
public:
    using QuickConnectWindow::accept;
};

class QuickConnectWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(QFontIcon::addFont(QStringLiteral(QUICKCONNECT_TEST_FONT_PATH)));
    }

    void publicKeyAuthenticationEmitsKeyConfiguration()
    {
        TestQuickConnectWindow window;
        window.setProtocol(QuickConnectWindow::SSH2);

        auto *hostname = window.findChild<QLineEdit *>("lineEditHostname");
        auto *username = window.findChild<QLineEdit *>("lineEditUsername");
        auto *authMethod = window.findChild<QComboBox *>("comboBoxAuthMethod");
        auto *privateKey = window.findChild<QLineEdit *>("lineEditPrivateKey");
        auto *publicKey = window.findChild<QLineEdit *>("lineEditPublicKey");
        auto *passphrase = window.findChild<QLineEdit *>("lineEditPassphrase");

        QVERIFY(hostname);
        QVERIFY(username);
        QVERIFY(authMethod);
        QVERIFY(privateKey);
        QVERIFY(publicKey);
        QVERIFY(passphrase);

        hostname->setText("example.test");
        username->setText("test-user");
        authMethod->setCurrentIndex(QuickConnectWindow::SshAuthPublicKey);
        privateKey->setText("/keys/id_ed25519");
        publicKey->setText("/keys/id_ed25519.pub");
        passphrase->setText("key-passphrase");

        QSignalSpy spy(&window, &QuickConnectWindow::sendQuickConnectData);
        QVERIFY(spy.isValid());
        window.accept();

        QCOMPARE(spy.count(), 1);
        const auto data = qvariant_cast<QuickConnectWindow::QuickConnectData>(spy.takeFirst().at(0));
        QCOMPARE(data.type, QuickConnectWindow::SSH2);
        QCOMPARE(data.SSH2Data.authType, QuickConnectWindow::SshAuthPublicKey);
        QCOMPARE(data.SSH2Data.hostname, QString("example.test"));
        QCOMPARE(data.SSH2Data.username, QString("test-user"));
        QVERIFY(data.SSH2Data.password.isEmpty());
        QCOMPARE(data.SSH2Data.privateKey, QString("/keys/id_ed25519"));
        QCOMPARE(data.SSH2Data.publicKey, QString("/keys/id_ed25519.pub"));
        QCOMPARE(data.SSH2Data.passphrase, QString("key-passphrase"));
    }

    void passwordAuthenticationClearsKeyConfiguration()
    {
        TestQuickConnectWindow window;
        window.setProtocol(QuickConnectWindow::SSH2);

        auto *username = window.findChild<QLineEdit *>("lineEditUsername");
        auto *authMethod = window.findChild<QComboBox *>("comboBoxAuthMethod");
        auto *password = window.findChild<QLineEdit *>("lineEditPassword");
        auto *privateKey = window.findChild<QLineEdit *>("lineEditPrivateKey");
        auto *publicKey = window.findChild<QLineEdit *>("lineEditPublicKey");
        auto *passphrase = window.findChild<QLineEdit *>("lineEditPassphrase");

        QVERIFY(username);
        QVERIFY(authMethod);
        QVERIFY(password);
        QVERIFY(privateKey);
        QVERIFY(publicKey);
        QVERIFY(passphrase);

        username->setText("test-user");
        authMethod->setCurrentIndex(QuickConnectWindow::SshAuthPassword);
        password->setText("login-password");
        privateKey->setText("/keys/ignored");
        publicKey->setText("/keys/ignored.pub");
        passphrase->setText("ignored-passphrase");

        QSignalSpy spy(&window, &QuickConnectWindow::sendQuickConnectData);
        QVERIFY(spy.isValid());
        window.accept();

        QCOMPARE(spy.count(), 1);
        const auto data = qvariant_cast<QuickConnectWindow::QuickConnectData>(spy.takeFirst().at(0));
        QCOMPARE(data.SSH2Data.authType, QuickConnectWindow::SshAuthPassword);
        QCOMPARE(data.SSH2Data.password, QString("login-password"));
        QVERIFY(data.SSH2Data.privateKey.isEmpty());
        QVERIFY(data.SSH2Data.publicKey.isEmpty());
        QVERIFY(data.SSH2Data.passphrase.isEmpty());
    }

    void setQuickConnectDataRestoresPublicKeyFields()
    {
        TestQuickConnectWindow window;
        QuickConnectWindow::QuickConnectData data{};
        data.type = QuickConnectWindow::SSH2;
        data.SSH2Data.hostname = "example.test";
        data.SSH2Data.port = 22;
        data.SSH2Data.username = "test-user";
        data.SSH2Data.authType = QuickConnectWindow::SshAuthPublicKey;
        data.SSH2Data.privateKey = "/keys/id_ed25519";
        data.SSH2Data.publicKey = "/keys/id_ed25519.pub";
        data.SSH2Data.passphrase = "key-passphrase";

        window.setQuickConnectData(data);

        auto *authMethod = window.findChild<QComboBox *>("comboBoxAuthMethod");
        auto *privateKey = window.findChild<QLineEdit *>("lineEditPrivateKey");
        auto *publicKey = window.findChild<QLineEdit *>("lineEditPublicKey");
        auto *passphrase = window.findChild<QLineEdit *>("lineEditPassphrase");
        auto *password = window.findChild<QLineEdit *>("lineEditPassword");

        QVERIFY(authMethod);
        QVERIFY(privateKey);
        QVERIFY(publicKey);
        QVERIFY(passphrase);
        QVERIFY(password);
        QCOMPARE(authMethod->currentIndex(), QuickConnectWindow::SshAuthPublicKey);
        QCOMPARE(privateKey->text(), data.SSH2Data.privateKey);
        QCOMPARE(publicKey->text(), data.SSH2Data.publicKey);
        QCOMPARE(passphrase->text(), data.SSH2Data.passphrase);
        QVERIFY(password->isHidden());
    }
};

QTEST_MAIN(QuickConnectWindowTest)

#include "quickconnectwindow_test.moc"
