#include <QtTest>
#include <QPointer>
#include <QTemporaryDir>
#include <QUuid>
#include <memory>
#include "sshclient.h"
#include "sshshell.h"
#include "sshsftp.h"
#include "sshscpget.h"
#include "sshscpsend.h"

class QtSshIntegrationTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_local;
    std::unique_ptr<SshClient> m_client;
    QStringList m_remoteFiles;
    QTimer m_watchdog;

    bool connectClient()
    {
        if(!m_client)
        {
            m_client = std::make_unique<SshClient>("integration");
            m_client->setKownHostFile(m_local.filePath("known_hosts"));
            m_client->setPassphrase(QString::fromUtf8(qgetenv("QTSSH_TEST_PASSWORD")));
            connect(m_client.get(), &SshClient::hostKeyVerificationRequired, this,
                    [](const QString &, quint16, const QString &fingerprint, bool, bool *accepted) {
                *accepted = fingerprint == qEnvironmentVariable("QTSSH_TEST_FINGERPRINT");
            });
        }
        return m_client->connectToHost(qEnvironmentVariable("QTSSH_TEST_USER"),
                                      qEnvironmentVariable("QTSSH_TEST_HOST"), 22, {"password"}, 5000) == 0
                && QTest::qWaitFor([&] { return m_client->sshState() == SshClient::Ready; }, 7000);
    }

    SshSFtp *sftpChannel()
    {
        auto *sftp = m_client->getChannel<SshSFtp>("sftp");
        m_client->startChannel(sftp);
        sftp->sshDataReceived();
        return sftp;
    }

private slots:
    void initTestCase()
    {
        if(qEnvironmentVariableIsEmpty("QTSSH_TEST_HOST") || qEnvironmentVariableIsEmpty("QTSSH_TEST_USER")
                || qEnvironmentVariableIsEmpty("QTSSH_TEST_PASSWORD") || qEnvironmentVariableIsEmpty("QTSSH_TEST_FINGERPRINT"))
            QSKIP("Set QTSSH_TEST_HOST, QTSSH_TEST_USER, QTSSH_TEST_PASSWORD and QTSSH_TEST_FINGERPRINT to opt in");
        QVERIFY(m_local.isValid());
        m_watchdog.setSingleShot(true);
        connect(&m_watchdog, &QTimer::timeout, this, [] { qFatal("Live SSH test exceeded 20 seconds"); });
    }
    void init()
    {
        m_watchdog.start(20000);
        QVERIFY2(connectClient(), "SSH authentication or host-key verification failed");
    }
    void cleanup()
    {
        if(!m_remoteFiles.isEmpty())
        {
            if(m_client->sshState() != SshClient::Ready)
            {
                m_client.reset();
                QVERIFY2(connectClient(), "Failed to reconnect for temporary-file cleanup");
            }
            auto *sftp = sftpChannel();
            QTRY_COMPARE_WITH_TIMEOUT(sftp->channelState(), SshChannel::Ready, 5000);
            for(const QString &path : std::as_const(m_remoteFiles))
                QVERIFY2(sftp->unlink(path), qPrintable("Failed to remove temporary file " + path));
            m_remoteFiles.clear();
        }
        if(m_client && m_client->sshState() == SshClient::Ready)
        {
            m_client->disconnectFromHost();
            QTRY_COMPARE_WITH_TIMEOUT(m_client->sshState(), SshClient::Unconnected, 5000);
        }
        m_client.reset();
        m_watchdog.stop();
    }
    void idleKeepalive()
    {
        QTest::qWait(3500);
        QCOMPARE(m_client->sshState(), SshClient::Ready);
    }
    void shellInputAndClose()
    {
        QPointer<SshShell> shell = m_client->getChannel<SshShell>("shell");
        m_client->startChannel(shell.data());
        QSignalSpy failures(shell.data(), &SshShell::failed);
        QByteArray output;
        connect(shell, &SshShell::readyRead, this, [&](const char *data, int size) { output.append(data, size); });
        const QByteArray command("printf 'QTSSH_%s\\n' INPUT_OK\n");
        QCOMPARE(shell->sendData(command.constData(), command.size()), command.size());
        shell->sshDataReceived();
        QTRY_VERIFY_WITH_TIMEOUT(output.contains("QTSSH_INPUT_OK"), 5000);
        shell->close();
        QTRY_VERIFY_WITH_TIMEOUT(!shell, 5000);
        QCOMPARE(failures.count(), 0);
    }
    void sftpAndScpRoundTrip()
    {
        const QString base = "/tmp/quardcrt-test-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString remote = base + "-sftp";
        const QString scpRemote = base + "-scp";
        m_remoteFiles = {remote, scpRemote};
        qInfo().noquote() << "Temporary remote files:" << remote << scpRemote;
        QByteArray payload;
        for(int i = 0; i < 65536; ++i)
            payload.append(static_cast<char>(i % 251));
        QFile source(m_local.filePath("source"));
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write(payload), qint64(payload.size()));
        source.close();
        auto *sftp = sftpChannel();
        QTRY_COMPARE_WITH_TIMEOUT(sftp->channelState(), SshChannel::Ready, 5000);
        QCOMPARE(sftp->send(source.fileName(), remote), remote);
        QVERIFY(sftp->get(remote, m_local.filePath("sftp-download"), true));
        QFile downloaded(m_local.filePath("sftp-download"));
        QVERIFY(downloaded.open(QIODevice::ReadOnly));
        QCOMPARE(downloaded.readAll(), payload);

        QPointer<SshScpGet> get = m_client->getChannel<SshScpGet>("scp-get");
        m_client->startChannel(get.data());
        QSignalSpy getFinished(get.data(), &SshScpGet::finished);
        QSignalSpy getFailed(get.data(), &SshScpGet::failed);
        get->get(remote, m_local.filePath("scp-download"));
        QTRY_VERIFY_WITH_TIMEOUT(!get, 5000);
        QCOMPARE(getFinished.count(), 1);
        QCOMPARE(getFailed.count(), 0);
        QFile scpDownloaded(m_local.filePath("scp-download"));
        QVERIFY(scpDownloaded.open(QIODevice::ReadOnly));
        QCOMPARE(scpDownloaded.readAll(), payload);

        QPointer<SshScpSend> send = m_client->getChannel<SshScpSend>("scp-send");
        m_client->startChannel(send.data());
        QSignalSpy sendFinished(send.data(), &SshScpSend::finished);
        QSignalSpy sendFailed(send.data(), &SshScpSend::failed);
        send->send(source.fileName(), scpRemote);
        QTRY_VERIFY_WITH_TIMEOUT(!send, 5000);
        QCOMPARE(sendFinished.count(), 1);
        QCOMPARE(sendFailed.count(), 0);
        QVERIFY(sftp->get(scpRemote, m_local.filePath("scp-send-check"), true));
        QFile check(m_local.filePath("scp-send-check"));
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), payload);
    }
    void connectionLossAndReconnect()
    {
        QPointer<SshShell> shell = m_client->getChannel<SshShell>("shell");
        m_client->startChannel(shell.data());
        shell->sshDataReceived();
        QTRY_VERIFY_WITH_TIMEOUT(shell && shell->channelState() == SshChannel::Ready, 5000);
        QSignalSpy errors(m_client.get(), &SshClient::sshError);
        auto *socket = m_client->findChild<QTcpSocket *>();
        QVERIFY(socket);
        socket->abort();
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 5000);
        QVERIFY(!shell);
        QVERIFY(!m_client->session());
        QVERIFY(connectClient());
    }
    void destructionWithActiveChannel()
    {
        QPointer<SshShell> shell = m_client->getChannel<SshShell>("shell");
        m_client->startChannel(shell.data());
        shell->sshDataReceived();
        QTRY_VERIFY_WITH_TIMEOUT(shell && shell->channelState() == SshChannel::Ready, 5000);
        QElapsedTimer timer;
        timer.start();
        m_client.reset();
        QVERIFY(!shell);
        QVERIFY(timer.elapsed() < 1000);
    }
};

QTEST_GUILESS_MAIN(QtSshIntegrationTest)
#include "qtssh_integration_test.moc"
