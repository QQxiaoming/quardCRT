#include <QtTest>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QTcpServer>

#include "sftpwindow.h"
#include "sshclient.h"
#include "sshsftpcommandsend.h"
#include "sshsftpcommandget.h"
#include "sshsftpcommandreaddir.h"
#include "sshshell.h"
#include "sshprocess.h"

#ifdef Q_OS_LINUX
static QByteArray mockHostKey(40, 'a');
static QByteArray mockPath;
static int mockSftpReads = 0;
static int mockAuthAttempts = 0;
static int mockWriteRetries = 0;
static QByteArray mockWritten;
static QList<QByteArray> mockWriteRequests;
static bool mockProcessOutput = false;

extern "C" int libssh2_session_handshake(LIBSSH2_SESSION *, libssh2_socket_t) { return 0; }
extern "C" const char *libssh2_session_hostkey(LIBSSH2_SESSION *, size_t *len, int *type)
{
    *len = mockHostKey.size();
    *type = LIBSSH2_HOSTKEY_TYPE_RSA;
    return mockHostKey.constData();
}
extern "C" const char *libssh2_hostkey_hash(LIBSSH2_SESSION *, int)
{
    static const char hash[16] = {};
    return hash;
}
extern "C" int libssh2_userauth_password_ex(LIBSSH2_SESSION *, const char *, unsigned int,
                                             const char *, unsigned int,
                                             LIBSSH2_PASSWD_CHANGEREQ_FUNC((*)))
{
    ++mockAuthAttempts;
    return LIBSSH2_ERROR_AUTHENTICATION_FAILED;
}
extern "C" LIBSSH2_SFTP_HANDLE *libssh2_sftp_open_ex(LIBSSH2_SFTP *, const char *path,
                                                       unsigned int len, unsigned long, long, int)
{
    mockPath = QByteArray(path, len);
    return reinterpret_cast<LIBSSH2_SFTP_HANDLE *>(quintptr(1));
}
extern "C" ssize_t libssh2_sftp_read(LIBSSH2_SFTP_HANDLE *, char *, size_t)
{
    ++mockSftpReads;
    return 0;
}
extern "C" ssize_t libssh2_sftp_write(LIBSSH2_SFTP_HANDLE *, const char *, size_t)
{
    return LIBSSH2_ERROR_SFTP_PROTOCOL;
}
extern "C" int libssh2_sftp_readdir_ex(LIBSSH2_SFTP_HANDLE *, char *, size_t, char *, size_t,
                                         LIBSSH2_SFTP_ATTRIBUTES *)
{
    return LIBSSH2_ERROR_SFTP_PROTOCOL;
}
extern "C" int libssh2_sftp_close_handle(LIBSSH2_SFTP_HANDLE *) { return 0; }
extern "C" LIBSSH2_CHANNEL *libssh2_channel_open_ex(LIBSSH2_SESSION *, const char *, unsigned int,
                                                       unsigned int, unsigned int, const char *, unsigned int)
{
    return reinterpret_cast<LIBSSH2_CHANNEL *>(quintptr(1));
}
extern "C" int libssh2_channel_request_pty_ex(LIBSSH2_CHANNEL *, const char *, unsigned int,
                                                const char *, unsigned int, int, int, int, int) { return 0; }
extern "C" int libssh2_channel_process_startup(LIBSSH2_CHANNEL *, const char *, unsigned int,
                                                const char *, unsigned int) { return 0; }
extern "C" ssize_t libssh2_channel_write_ex(LIBSSH2_CHANNEL *, int, const char *data, size_t size)
{
    mockWriteRequests.append(QByteArray(data, size));
    if(mockWriteRetries > 0) {
        --mockWriteRetries;
        return LIBSSH2_ERROR_EAGAIN;
    }
    const size_t count = qMin(size, size_t(2));
    mockWritten.append(data, count);
    return count;
}
extern "C" ssize_t libssh2_channel_read_ex(LIBSSH2_CHANNEL *, int stream, char *data, size_t)
{
    if(mockProcessOutput && stream == 0) {
        mockProcessOutput = false;
        *data = 'A';
        return 1;
    }
    return LIBSSH2_ERROR_EAGAIN;
}
extern "C" int libssh2_channel_eof(LIBSSH2_CHANNEL *) { return 0; }
extern "C" int libssh2_channel_close(LIBSSH2_CHANNEL *) { return 0; }
extern "C" int libssh2_channel_wait_closed(LIBSSH2_CHANNEL *) { return 0; }
extern "C" int libssh2_channel_free(LIBSSH2_CHANNEL *) { return 0; }
#endif

class SftpWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void localPathOnReturn();
    void invalidLocalPathOnReturn();
    void remotePathOnReturn();
    void transferQueueReportsFailure();
    void uploadRejectsMissingSource();
    void mkpathStopsWhenChannelClosed();
#ifdef Q_OS_LINUX
    void transferErrorsAndUtf8Path();
    void hostKeyTrustAndMismatch();
    void shellRetriesPartialWrites();
    void processWaitsForEof();
#endif
};

void SftpWindowTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName("tst_sftpwindow");
}

void SftpWindowTest::localPathOnReturn()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir(directory.path()).mkdir("child"));
    QFile file(directory.filePath("child/test.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();

    SftpWindow window;
    auto *path = window.findChild<QLineEdit *>("lineEditPathLocal");
    auto *tree = window.findChild<QTreeView *>("treeViewLocal");
    QVERIFY(path);
    QVERIFY(tree);
    auto *model = qobject_cast<QNativeFileSystemModel *>(tree->model());
    QVERIFY(model);

    path->setText(directory.path());
    QTest::keyClick(path, Qt::Key_Return);
    QCOMPARE(model->rootPath(), directory.path());
    QCOMPARE(model->rowCount(tree->rootIndex()), 1);
    QCOMPARE(model->data(model->index(0, 0, tree->rootIndex()), Qt::DisplayRole).toString(), QString("child"));

    path->setText("child");
    QTest::keyClick(path, Qt::Key_Enter);
    QCOMPARE(model->rootPath(), directory.filePath("child"));
    QCOMPARE(path->text(), model->rootPath());
    QCOMPARE(model->data(model->index(0, 0, tree->rootIndex()), Qt::DisplayRole).toString(), QString("test.txt"));
}

void SftpWindowTest::invalidLocalPathOnReturn()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile file(directory.filePath("file.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();

    SftpWindow window;
    auto *path = window.findChild<QLineEdit *>("lineEditPathLocal");
    auto *tree = window.findChild<QTreeView *>("treeViewLocal");
    QVERIFY(path);
    QVERIFY(tree);
    auto *model = qobject_cast<QNativeFileSystemModel *>(tree->model());
    QVERIFY(model);
    const QString originalPath = model->rootPath();

    for (const QString &invalidPath : {directory.filePath("missing"), file.fileName(), QString()}) {
        path->setText(invalidPath);
        bool warningShown = false;
        QTimer::singleShot(0, &window, [&warningShown]() {
            auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (warning) {
                warningShown = true;
                warning->accept();
            }
        });
        QTest::keyClick(path, Qt::Key_Return);
        QVERIFY(warningShown);
        QCOMPARE(model->rootPath(), originalPath);
        QCOMPARE(path->text(), originalPath);
    }
}

void SftpWindowTest::remotePathOnReturn()
{
    SftpWindow window;
    auto *path = window.findChild<QLineEdit *>("lineEditPathRemote");
    auto *button = window.findChild<QToolButton *>("toolButtonPathRemote");
    QVERIFY(path);
    QVERIFY(button);
    QSignalSpy clicked(button, &QToolButton::clicked);
    path->setText("/somewhere");
    bool warningShown = false;
    QTimer::singleShot(0, &window, [&warningShown]() {
        auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (warning) {
            warningShown = true;
            warning->accept();
        }
    });
    QTest::keyClick(path, Qt::Key_Return);
    QCOMPARE(clicked.count(), 1);
    QVERIFY(warningShown);
    QVERIFY(path->text().isEmpty());
}

void SftpWindowTest::transferQueueReportsFailure()
{
    SftpTransferQueue queue;
    QSignalSpy finished(&queue, &SftpTransferQueue::taskFinished);
    SftpTransferQueue::task_t first{0, "missing", "/remote", SftpTransferQueue::Upload};
    SftpTransferQueue::task_t second{0, "/remote", "missing", SftpTransferQueue::Download};
    queue.addTask(first);
    queue.addTask(second);
    QVERIFY(first.id != second.id);
    QVERIFY(queue.isBusy());
    QTRY_COMPARE(finished.count(), 2);
    QCOMPARE(finished.at(0).at(0).toULongLong(), first.id);
    QCOMPARE(finished.at(0).at(1).toBool(), false);
    QCOMPARE(finished.at(1).at(0).toULongLong(), second.id);
    QCOMPARE(finished.at(1).at(1).toBool(), false);
    QVERIFY(!queue.isBusy());
}

void SftpWindowTest::uploadRejectsMissingSource()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SshClient client;
    SshSFtp *sftp = client.getChannel<SshSFtp>("test");
    SshSftpCommandSend command(directory.filePath("missing"), "/remote", *sftp);
    command.process();
    QCOMPARE(command.state(), SshSftpCommand::Error);
    QVERIFY(!command.errMsg().isEmpty());
}

void SftpWindowTest::mkpathStopsWhenChannelClosed()
{
    SshClient client;
    SshSFtp *sftp = client.getChannel<SshSFtp>("test");
    sftp->setChannelState(SshChannel::Free);
    QVERIFY(!sftp->mkpath("/missing/child"));
    QVERIFY(!sftp->mkpath("relative/child"));
}

#ifdef Q_OS_LINUX
void SftpWindowTest::transferErrorsAndUtf8Path()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile source(directory.filePath("source"));
    QVERIFY(source.open(QIODevice::WriteOnly));
    QCOMPARE(source.write("data"), qint64(4));
    source.close();

    SshClient client;
    SshSFtp *sftp = client.getChannel<SshSFtp>("test");
    const QString remote = QString::fromUtf8("/目录/文件");
    SshSftpCommandSend send(source.fileName(), remote, *sftp);
    send.process();
    QCOMPARE(mockPath, remote.toUtf8());
    QCOMPARE(send.state(), SshSftpCommand::Closing);
    send.process();
    QCOMPARE(send.state(), SshSftpCommand::Error);
    QVERIFY(!send.errMsg().isEmpty());

    QFile invalidOutput(directory.path());
    mockSftpReads = 0;
    SshSftpCommandGet get(invalidOutput, remote, *sftp);
    get.process();
    QCOMPARE(get.state(), SshSftpCommand::Closing);
    QCOMPARE(mockSftpReads, 0);
    get.process();
    QCOMPARE(get.state(), SshSftpCommand::Error);

    SshSftpCommandReadDir list(remote, *sftp);
    list.process();
    QCOMPARE(list.state(), SshSftpCommand::Error);
    QVERIFY(!list.errMsg().isEmpty());
}

void SftpWindowTest::hostKeyTrustAndMismatch()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const QString knownHosts = directory.filePath("known_hosts");
    mockAuthAttempts = 0;
    mockHostKey = QByteArray(40, 'a');

    QList<bool> changedPrompts;
    auto connectClient = [&](quint16 port, bool accept, int &prompts,
                             const std::function<void()> &onPrompt = {}) {
        SshClient client;
        client.setKownHostFile(knownHosts);
        client.setPassphrase("test");
        connect(&client, &SshClient::hostKeyVerificationRequired, &client,
                [&](const QString &, quint16, const QString &fingerprint, bool changed, bool *accepted) {
            ++prompts;
            changedPrompts.append(changed);
            QVERIFY(fingerprint.startsWith("SHA256:"));
            if(onPrompt)
                onPrompt();
            *accepted = accept;
        });
        QSignalSpy errors(&client, &SshClient::sshError);
        client.connectToHost("test", "127.0.0.1", port, {"password"}, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 5000);
    };

    int prompts = 0;
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 1);
    QCOMPARE(mockAuthAttempts, 0);
    QVERIFY(!QFile::exists(knownHosts));
    connectClient(server.serverPort(), true, prompts);
    QCOMPARE(prompts, 2);
    QCOMPARE(mockAuthAttempts, 1);
    QVERIFY(QFile::exists(knownHosts));
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 2);
    QCOMPARE(mockAuthAttempts, 2);
    QTcpServer otherServer;
    QVERIFY(otherServer.listen(QHostAddress::LocalHost));
    connectClient(otherServer.serverPort(), true, prompts);
    QCOMPARE(prompts, 3);
    QCOMPARE(mockAuthAttempts, 3);

    mockHostKey = QByteArray(40, 'b');
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 4);
    QCOMPARE(mockAuthAttempts, 3);
    mockHostKey = QByteArray(40, 'a');
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 4);
    QCOMPARE(mockAuthAttempts, 4);
    mockHostKey = QByteArray(40, 'b');
    connectClient(server.serverPort(), true, prompts);
    QCOMPARE(prompts, 5);
    QCOMPARE(mockAuthAttempts, 5);
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 5);
    QCOMPARE(mockAuthAttempts, 6);
    mockHostKey = QByteArray(40, 'a');
    connectClient(otherServer.serverPort(), false, prompts);
    QCOMPARE(prompts, 5);
    QCOMPARE(mockAuthAttempts, 7);
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 6);
    QCOMPARE(mockAuthAttempts, 7);
    QCOMPARE(changedPrompts, QList<bool>({false, false, false, true, true, true}));

    connectClient(server.serverPort(), true, prompts, [&]() {
        QFile file(knownHosts);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray contents = file.readAll();
        file.close();
        const QByteArray oldKey = QByteArray(40, 'b').toBase64();
        QVERIFY(contents.contains(oldKey));
        contents.replace(oldKey, QByteArray(40, 'c').toBase64());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(contents), qint64(contents.size()));
    });
    QCOMPARE(prompts, 7);
    QCOMPARE(mockAuthAttempts, 7);
    mockHostKey = QByteArray(40, 'c');
    connectClient(server.serverPort(), false, prompts);
    QCOMPARE(prompts, 7);
    QCOMPARE(mockAuthAttempts, 8);
}

void SftpWindowTest::shellRetriesPartialWrites()
{
    SshClient client;
    SshShell *shell = client.getChannel<SshShell>("test");
    shell->sshDataReceived();
    QCOMPARE(shell->channelState(), SshChannel::Ready);
    mockWriteRetries = 2;
    mockWritten.clear();
    mockWriteRequests.clear();
    QCOMPARE(shell->sendData("abcde", 5), 5);
    QCOMPARE(shell->sendData("XY", 2), 2);
    QCOMPARE(mockWriteRequests, QList<QByteArray>({"abcde", "abcde"}));
    shell->sshDataReceived();
    QCOMPARE(mockWritten, QByteArray("abcdeXY"));
}

void SftpWindowTest::processWaitsForEof()
{
    SshClient client;
    SshProcess *process = client.getChannel<SshProcess>("test");
    mockProcessOutput = true;
    process->runCommand("command");
    QCOMPARE(process->result(), QByteArray("A"));
    QCOMPARE(process->channelState(), SshChannel::Ready);
}
#endif

QTEST_MAIN(SftpWindowTest)
#include "sftpwindow_test.moc"
