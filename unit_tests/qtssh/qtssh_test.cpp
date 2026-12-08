#include <QtTest>
#include <QPointer>
#include <QTcpServer>
#include <QTemporaryDir>
#include "sshclient.h"
#include "sshshell.h"
#include "sshscpget.h"
#include "sshscpsend.h"

#ifdef Q_OS_LINUX
namespace {
QByteArray incoming;
QByteArray written;
QList<int> closeResults;
QList<int> freeResults;
int writeRetries = 0;
int closeCalls = 0;
int freeCalls = 0;
bool remoteEof = false;
qint64 fileSize = 0;
bool failReads = false;

int nextResult(QList<int> &results)
{
    return results.isEmpty() ? 0 : results.takeFirst();
}
}

extern "C" int libssh2_session_handshake(LIBSSH2_SESSION *, libssh2_socket_t) { return 0; }
extern "C" const char *libssh2_session_hostkey(LIBSSH2_SESSION *, size_t *len, int *type)
{
    static const QByteArray key(40, 'a');
    *len = key.size();
    *type = LIBSSH2_HOSTKEY_TYPE_RSA;
    return key.constData();
}
extern "C" const char *libssh2_hostkey_hash(LIBSSH2_SESSION *, int)
{
    static const char hash[16] = {};
    return hash;
}
extern "C" int libssh2_userauth_password_ex(LIBSSH2_SESSION *, const char *, unsigned int,
                                           const char *, unsigned int, LIBSSH2_PASSWD_CHANGEREQ_FUNC((*))) { return 0; }
extern "C" int libssh2_userauth_authenticated(LIBSSH2_SESSION *) { return 1; }
extern "C" const char *libssh2_session_methods(LIBSSH2_SESSION *, int) { return "test"; }
extern "C" void libssh2_keepalive_config(LIBSSH2_SESSION *, int, unsigned int) {}
extern "C" int libssh2_keepalive_send(LIBSSH2_SESSION *, int *seconds)
{
    *seconds = 5;
    return 0;
}
extern "C" int libssh2_session_disconnect_ex(LIBSSH2_SESSION *, int, const char *, const char *) { return 0; }
extern "C" LIBSSH2_CHANNEL *libssh2_channel_open_ex(LIBSSH2_SESSION *, const char *, unsigned int,
                                                  unsigned int, unsigned int, const char *, unsigned int)
{
    return reinterpret_cast<LIBSSH2_CHANNEL *>(quintptr(1));
}
extern "C" int libssh2_channel_request_pty_ex(LIBSSH2_CHANNEL *, const char *, unsigned int,
                                             const char *, unsigned int, int, int, int, int) { return 0; }
extern "C" int libssh2_channel_process_startup(LIBSSH2_CHANNEL *, const char *, unsigned int,
                                             const char *, unsigned int) { return 0; }
extern "C" LIBSSH2_CHANNEL *libssh2_scp_send64(LIBSSH2_SESSION *, const char *, int,
                                              libssh2_int64_t, time_t, time_t)
{
    return reinterpret_cast<LIBSSH2_CHANNEL *>(quintptr(1));
}
extern "C" LIBSSH2_CHANNEL *libssh2_scp_recv2(LIBSSH2_SESSION *, const char *, libssh2_struct_stat *info)
{
    *info = {};
    info->st_size = fileSize;
    return reinterpret_cast<LIBSSH2_CHANNEL *>(quintptr(1));
}
extern "C" ssize_t libssh2_channel_write_ex(LIBSSH2_CHANNEL *, int, const char *data, size_t size)
{
    if(writeRetries > 0) {
        --writeRetries;
        return LIBSSH2_ERROR_EAGAIN;
    }
    written.append(data, static_cast<qsizetype>(size));
    return static_cast<ssize_t>(size);
}
extern "C" ssize_t libssh2_channel_read_ex(LIBSSH2_CHANNEL *, int stream, char *data, size_t size)
{
    if(failReads)
        return LIBSSH2_ERROR_SOCKET_RECV;
    if(stream != 0 || incoming.isEmpty())
        return remoteEof ? 0 : LIBSSH2_ERROR_EAGAIN;
    const qsizetype amount = qMin(incoming.size(), static_cast<qsizetype>(size));
    memcpy(data, incoming.constData(), static_cast<size_t>(amount));
    incoming.remove(0, amount);
    return amount;
}
extern "C" int libssh2_channel_eof(LIBSSH2_CHANNEL *) { return remoteEof; }
extern "C" int libssh2_channel_close(LIBSSH2_CHANNEL *)
{
    ++closeCalls;
    return nextResult(closeResults);
}
extern "C" int libssh2_channel_wait_closed(LIBSSH2_CHANNEL *) { return LIBSSH2_ERROR_INVAL; }
extern "C" int libssh2_channel_free(LIBSSH2_CHANNEL *)
{
    ++freeCalls;
    return nextResult(freeResults);
}
#endif

class QtSshTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
#ifndef Q_OS_LINUX
        QSKIP("libssh2 symbol injection is supported by this suite on Linux only");
#endif
    }
#ifdef Q_OS_LINUX
    void init()
    {
        incoming.clear();
        written.clear();
        closeResults.clear();
        freeResults.clear();
        writeRetries = closeCalls = freeCalls = 0;
        remoteEof = failReads = false;
        fileSize = 0;
    }
    void shellQueuesBeforeReady()
    {
        SshClient client;
        auto *shell = client.getChannel<SshShell>("shell");
        QCOMPARE(shell->sendData("early", 5), 5);
        QVERIFY(written.isEmpty());
        writeRetries = 1;
        shell->sshDataReceived();
        QCOMPARE(shell->channelState(), SshChannel::Ready);
        shell->sshDataReceived();
        QCOMPARE(written, QByteArray("early"));
    }
    void shellCloseRetriesWithoutEof()
    {
        SshClient client;
        auto *shell = client.getChannel<SshShell>("shell");
        shell->sshDataReceived();
        QSignalSpy failed(shell, &SshShell::failed);
        closeResults = {LIBSSH2_ERROR_EAGAIN, 0};
        freeResults = {LIBSSH2_ERROR_EAGAIN, 0};
        shell->close();
        QCOMPARE(shell->channelState(), SshChannel::Close);
        shell->close();
        QCOMPARE(shell->channelState(), SshChannel::Freeing);
        shell->close();
        QCOMPARE(shell->channelState(), SshChannel::Free);
        shell->close();
        QCOMPARE(closeCalls, 2);
        QCOMPARE(freeCalls, 2);
        QCOMPARE(failed.count(), 0);
    }
    void shellFailureIsNotRepeated()
    {
        SshClient client;
        auto *shell = client.getChannel<SshShell>("shell");
        shell->sshDataReceived();
        QSignalSpy failed(shell, &SshShell::failed);
        closeResults = {LIBSSH2_ERROR_SOCKET_SEND};
        shell->close();
        shell->sshDataReceived();
        shell->close();
        QCOMPARE(failed.count(), 1);
        QCOMPARE(shell->channelState(), SshChannel::Free);
    }
    void scpSendWaitsForAckAndFree()
    {
        QTemporaryDir directory;
        QFile source(directory.filePath("source"));
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("data"), qint64(4));
        source.close();
        SshClient client;
        auto *scp = client.getChannel<SshScpSend>("scp");
        QSignalSpy finished(scp, &SshScpSend::finished);
        QSignalSpy failed(scp, &SshScpSend::failed);
        closeResults = {LIBSSH2_ERROR_EAGAIN, 0};
        freeResults = {LIBSSH2_ERROR_EAGAIN, 0};
        scp->send(source.fileName(), "/remote");
        QCOMPARE(written, QByteArray("data\0", 5));
        QCOMPARE(finished.count(), 0);
        incoming = QByteArray(1, '\0');
        scp->sshDataReceived();
        QCOMPARE(scp->channelState(), SshChannel::Close);
        scp->close();
        QCOMPARE(scp->channelState(), SshChannel::Freeing);
        QCOMPARE(finished.count(), 0);
        scp->close();
        scp->sshDataReceived();
        QCOMPARE(finished.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(scp->channelState(), SshChannel::Free);
        QCOMPARE(closeCalls, 2);
    }
    void scpGetWaitsForFree()
    {
        QTemporaryDir directory;
        const QString destination = directory.filePath("destination");
        fileSize = 4;
        incoming = QByteArray("data\0", 5);
        SshClient client;
        auto *scp = client.getChannel<SshScpGet>("scp");
        QSignalSpy finished(scp, &SshScpGet::finished);
        QSignalSpy failed(scp, &SshScpGet::failed);
        writeRetries = 1;
        closeResults = {LIBSSH2_ERROR_EAGAIN, 0};
        freeResults = {LIBSSH2_ERROR_EAGAIN, 0};
        scp->get("/remote", destination);
        QCOMPARE(finished.count(), 0);
        scp->sshDataReceived();
        QCOMPARE(written, QByteArray(1, '\0'));
        scp->close();
        QCOMPARE(finished.count(), 0);
        QVERIFY(!QFile::exists(destination));
        scp->close();
        scp->sshDataReceived();
        QCOMPARE(finished.count(), 1);
        QCOMPARE(failed.count(), 0);
        QFile file(destination);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("data"));
    }
    void scpFailurePreservesDestination()
    {
        QTemporaryDir directory;
        QFile file(directory.filePath("destination"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("original"), qint64(8));
        file.close();
        fileSize = 4;
        incoming = QByteArray("data\0", 5);
        closeResults = {LIBSSH2_ERROR_SOCKET_SEND};
        SshClient client;
        auto *scp = client.getChannel<SshScpGet>("scp");
        QSignalSpy finished(scp, &SshScpGet::finished);
        QSignalSpy failed(scp, &SshScpGet::failed);
        scp->get("/remote", file.fileName());
        scp->sshDataReceived();
        scp->close();
        QCOMPARE(finished.count(), 0);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(scp->channelState(), SshChannel::Free);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("original"));
    }
    void scpRejectsMissingStatus()
    {
        QTemporaryDir directory;
        fileSize = 4;
        incoming = "data";
        remoteEof = true;
        SshClient client;
        auto *scp = client.getChannel<SshScpGet>("scp");
        QSignalSpy finished(scp, &SshScpGet::finished);
        QSignalSpy failed(scp, &SshScpGet::failed);
        const QString destination = directory.filePath("destination");
        scp->get("/remote", destination);
        QCOMPARE(finished.count(), 0);
        QCOMPARE(failed.count(), 1);
        QVERIFY(!QFile::exists(destination));
    }
    void keepaliveStartsAtAuthentication()
    {
        QTemporaryDir directory;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        SshClient client;
        QVERIFY(connectClient(client, server, directory.filePath("known_hosts")));
        QVERIFY(QMetaObject::invokeMethod(&client, "_sendKeepAlive", Qt::DirectConnection));
        QCOMPARE(client.sshState(), SshClient::Ready);
        client.disconnectFromHost();
        QTRY_COMPARE(client.sshState(), SshClient::Unconnected);
        QVERIFY(!client.session());
    }
    void unexpectedDisconnectReleasesChannelsAndReconnects()
    {
        QTemporaryDir directory;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        SshClient client;
        const QString knownHosts = directory.filePath("known_hosts");
        QVERIFY(connectClient(client, server, knownHosts));
        QPointer<SshShell> shell = client.getChannel<SshShell>("shell");
        client.startChannel(shell.data());
        shell->sshDataReceived();
        QSignalSpy errors(&client, &SshClient::sshError);
        QTcpSocket *peer = server.nextPendingConnection();
        QVERIFY(peer);
        peer->abort();
        QTRY_COMPARE(errors.count(), 1);
        QVERIFY(!shell);
        QVERIFY(!client.session());
        QCOMPARE(client.sshState(), SshClient::Error);
        QVERIFY(connectClient(client, server, knownHosts));
        client.disconnectFromHost();
        QTRY_COMPARE(client.sshState(), SshClient::Unconnected);
    }
    void destructionDoesNotWaitForPeer()
    {
        QTemporaryDir directory;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        auto *client = new SshClient;
        QVERIFY(connectClient(*client, server, directory.filePath("known_hosts")));
        QPointer<SshShell> shell = client->getChannel<SshShell>("shell");
        client->startChannel(shell.data());
        QElapsedTimer timer;
        timer.start();
        delete client;
        QVERIFY(!shell);
        QVERIFY(timer.elapsed() < 1000);
    }
private:
    bool connectClient(SshClient &client, QTcpServer &server, const QString &knownHosts)
    {
        client.setKownHostFile(knownHosts);
        client.setPassphrase("test");
        connect(&client, &SshClient::hostKeyVerificationRequired, &client,
                [](const QString &, quint16, const QString &, bool, bool *accepted) { *accepted = true; },
                Qt::SingleShotConnection);
        client.connectToHost("test", "127.0.0.1", server.serverPort(), {"password"}, 3000);
        return QTest::qWaitFor([&] { return client.sshState() == SshClient::Ready && server.hasPendingConnections(); }, 3000);
    }
#endif
};

QTEST_GUILESS_MAIN(QtSshTest)
#include "qtssh_test.moc"
