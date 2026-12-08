#include "publickeymanager.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

class PublicKeyManagerTest : public QObject
{
    Q_OBJECT

private slots:
    void listsAndCopiesPublicKeys()
    {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const QString sshDirectory = QDir(home.path()).filePath(QStringLiteral(".ssh"));
        QVERIFY(QDir().mkpath(sshDirectory));

        const QByteArray key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAItest test@example";
        QFile publicKey(QDir(sshDirectory).filePath(QStringLiteral("id_ed25519.pub")));
        QVERIFY(publicKey.open(QIODevice::WriteOnly | QIODevice::Text));
        QCOMPARE(publicKey.write(key + '\n'), static_cast<qint64>(key.size() + 1));
        publicKey.close();

        PublicKeyManager dialog(nullptr, sshDirectory);
        auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("tableWidgetKeys"));
        auto *copyButton = dialog.findChild<QPushButton *>(QStringLiteral("buttonCopy"));
        QVERIFY(table);
        QVERIFY(copyButton);
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("id_ed25519.pub"));
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("ssh-ed25519"));
        QCOMPARE(table->item(0, 2)->text(), QStringLiteral("test@example"));

        table->selectRow(0);
        QVERIFY(copyButton->isEnabled());
        copyButton->click();
        QCOMPARE(QApplication::clipboard()->text().toUtf8(), key);
    }

    void deletesOnlyTheSelectedPublicKey()
    {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const QString sshDirectory = QDir(home.path()).filePath(QStringLiteral(".ssh"));
        QVERIFY(QDir().mkpath(sshDirectory));

        const QString privatePath = QDir(sshDirectory).filePath(QStringLiteral("id_ed25519"));
        QFile privateKey(privatePath);
        QVERIFY(privateKey.open(QIODevice::WriteOnly));
        QCOMPARE(privateKey.write("private"), qint64(7));
        privateKey.close();
        const QString publicPath = privatePath + QStringLiteral(".pub");
        QFile publicKey(publicPath);
        QVERIFY(publicKey.open(QIODevice::WriteOnly));
        const QByteArray publicKeyData = "ssh-ed25519 AAAA test";
        QCOMPARE(publicKey.write(publicKeyData), static_cast<qint64>(publicKeyData.size()));
        publicKey.close();

        PublicKeyManager dialog(nullptr, sshDirectory);
        auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("tableWidgetKeys"));
        auto *deleteButton = dialog.findChild<QPushButton *>(QStringLiteral("buttonDelete"));
        QVERIFY(table);
        QVERIFY(deleteButton);
        QCOMPARE(table->rowCount(), 1);
        table->selectRow(0);

        QTimer messageBoxConfirmer;
        messageBoxConfirmer.setInterval(10);
        connect(&messageBoxConfirmer, &QTimer::timeout, this, []() {
            if(auto *messageBox = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                if(auto *yesButton = messageBox->button(QMessageBox::Yes)) {
                    yesButton->click();
                }
            }
        });
        messageBoxConfirmer.start();
        deleteButton->click();
        messageBoxConfirmer.stop();

        QCOMPARE(table->rowCount(), 0);
        QVERIFY(QFileInfo::exists(privatePath));
        QVERIFY(!QFileInfo::exists(publicPath));
    }
};

QTEST_MAIN(PublicKeyManagerTest)

#include "publickeymanager_test.moc"
