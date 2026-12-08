#include "sshclient.h"
#include <QTemporaryFile>
#include <QDir>
#include <QEventLoop>
#include <QDateTime>
#include <QCoreApplication>
#include <QNetworkProxy>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QPointer>
#include <QSaveFile>
#include <QLockFile>
#include "sshtunnelin.h"
#include "sshtunnelout.h"
#include "sshprocess.h"
#include "sshscpsend.h"
#include "sshscpget.h"
#include "sshsftp.h"
#include "cerrno"

Q_LOGGING_CATEGORY(sshclient, "ssh.client", QtWarningMsg)

#if !defined(MAX_LOST_KEEP_ALIVE)

/*
 * Maximum keep alive cycle (generally 5s) before connection is
 * considered as lost
 * Default: 6 (30s)
 */
#define MAX_LOST_KEEP_ALIVE 6
#endif
#define KEEP_ALIVE_INTERVAL 5

int SshClient::s_nbInstance = 0;
bool SshClient::s_libssh2Initialized = false;

static ssize_t qt_callback_libssh_recv(int socket,void *buffer, size_t length,int flags, void **abstract)
{
    Q_UNUSED(socket)
    Q_UNUSED(flags)

    QTcpSocket * c = reinterpret_cast<QTcpSocket *>(* abstract);
    if(c->bytesAvailable() == 0 && c->state() != QAbstractSocket::ConnectedState)
        return 0;
    qint64 r = c->read(reinterpret_cast<char *>(buffer), static_cast<qint64>(length));
    if (r == 0)
    {
        return -EAGAIN;
    }
    return r < 0 ? -EIO : static_cast<ssize_t>(r);
}

static ssize_t qt_callback_libssh_send(int socket,const void * buffer, size_t length,int flags, void ** abstract)
{
    Q_UNUSED(socket)
    Q_UNUSED(flags)

    QTcpSocket * c = reinterpret_cast<QTcpSocket *>(* abstract);
    if(c->state() != QAbstractSocket::ConnectedState)
        return -EPIPE;
    qint64 r = c->write(reinterpret_cast<const char *>(buffer), static_cast<qint64>(length));
    if (r == 0)
    {
        return -EAGAIN;
    }
    return r < 0 ? -EIO : static_cast<ssize_t>(r);
}

void SshClient::setProxy(QNetworkProxy *proxy)
{
    m_proxy = proxy;
}

void SshClient::setConnectTimeout(int timeoutMsec)
{
    m_connTimeoutCnt = timeoutMsec;
}

SshClient::SshClient(const QString &name, QObject * parent):
    QObject(parent),
    m_name(name),
    m_socket(this)
{
    m_sshErrorString = "Unknown LIBSSH2 ERROR";
    /* New implementation */
    QObject::connect(this, &SshClient::sshEvent, this, &SshClient::_ssh_processEvent, Qt::QueuedConnection);
    QObject::connect(&m_socket, &QTcpSocket::connected,      this, &SshClient::_connection_socketConnected);
    QObject::connect(&m_socket, &QTcpSocket::disconnected,   this, &SshClient::_connection_socketDisconnected);
#if QT_VERSION >= QT_VERSION_CHECK(5,15,0)
    QObject::connect(&m_socket, &QAbstractSocket::errorOccurred,
                                                             this, &SshClient::_connection_socketError);
#else
    QObject::connect(&m_socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                                                             this, &SshClient::_connection_socketError);
#endif
    QObject::connect(&m_socket, &QTcpSocket::readyRead, this, [this]() {
        if(m_sshState == SshState::Ready)
            m_lastProofOfLive = QDateTime::currentMSecsSinceEpoch();
        _ssh_processEvent();
    }, Qt::QueuedConnection);
    QObject::connect(&m_socket, &QTcpSocket::bytesWritten,   this, &SshClient::_ssh_processEvent, Qt::QueuedConnection);
    QObject::connect(&m_connectionTimeout, &QTimer::timeout, this, &SshClient::_connection_socketTimeout);
    QObject::connect(&m_keepalive,&QTimer::timeout,          this, &SshClient::_sendKeepAlive);

    if(s_nbInstance == 0)
    {
        qCDebug(sshclient) << m_name << ": libssh2_init()";
        const int ret = libssh2_init(0);
        s_libssh2Initialized = (ret == 0);
        if(!s_libssh2Initialized)
            qCCritical(sshclient) << "libssh2_init failed:" << ret;
    }
    ++s_nbInstance;

    qCDebug(sshclient) << m_name << ": created " << this;
}

SshClient::~SshClient()
{
    qCDebug(sshclient) << m_name << ": SshClient::~SshClient() " << this;
    m_keepalive.stop();
    m_connectionTimeout.stop();
    QObject::disconnect(&m_socket, nullptr, this, nullptr);
    m_socket.abort();
    if(!releaseSession())
        qCWarning(sshclient) << m_name << "SSH session cleanup did not complete during destruction";
    --s_nbInstance;
    if(s_nbInstance == 0)
    {
        qCDebug(sshclient) << m_name << ": libssh2_exit()";
        if(s_libssh2Initialized)
            libssh2_exit();
        s_libssh2Initialized = false;
    }
    qCDebug(sshclient) << m_name << ": destroyed";
}

bool SshClient::releaseSession()
{
    // Delete wrappers before libssh2 frees their native channels, including unstarted ones.
    const auto channels = findChildren<SshChannel *>(QString(), Qt::FindDirectChildrenOnly);
    for(SshChannel *channel : channels)
    {
        QObject::disconnect(channel, nullptr, this, nullptr);
        delete channel;
    }
    if(!m_channels.isEmpty())
    {
        m_channels.clear();
        emit channelsChanged(0);
    }
    if(m_knownHosts)
    {
        libssh2_knownhost_free(m_knownHosts);
        m_knownHosts = nullptr;
    }
    if(m_session)
    {
        const int ret = libssh2_session_free(m_session);
        if(ret != 0)
        {
            if(ret != LIBSSH2_ERROR_EAGAIN)
                qCWarning(sshclient) << m_name << "Failed to free SSH session:" << ret;
            return false;
        }
        m_session = nullptr;
    }
    return true;
}

QString SshClient::getName() const
{
    return m_name;
}

bool SshClient::takeChannelCreationMutex(void *identifier)
{
    if ( ! channelCreationInProgress.tryLock() && currentLockerForChannelCreation != identifier )
    {
        qCDebug(sshclient) << "takeChannelCreationMutex another channel is already been created, have to wait";
        return false;
    }
    currentLockerForChannelCreation = identifier;
    return true;
}

void SshClient::releaseChannelCreationMutex(void *identifier)
{
    if ( currentLockerForChannelCreation == identifier )
    {
        channelCreationInProgress.unlock();
        currentLockerForChannelCreation = nullptr;
    }
    else
    {
        qCCritical(sshclient) << "Trying to release channel mutex but it doesn't host it";
    }
}

LIBSSH2_SESSION *SshClient::session()
{
    return m_session;
}

int SshClient::connectToHost(const QString &user, const QString &host, quint16 port, QByteArrayList methodes, int connTimeoutMsec)
{
    if(!s_libssh2Initialized)
    {
        setSSHErrorString("Failed to initialize libssh2");
        setSshState(SshState::Error);
        emit sshEvent();
        return -1;
    }
    if(sshState() != SshState::Unconnected && sshState() != SshState::Error)
    {
        qCCritical(sshclient) << m_name << "Allready connected";
        return 0;
    }
    if(m_session)
    {
        setSSHErrorString("Previous SSH session has not been released");
        qCWarning(sshclient) << m_name << sshErrorString();
        emit sshError();
        return -1;
    }
    qCDebug(sshclient) << m_name << "connectToHost:" << user << "@" << host << ":" << port;

    m_connTimeoutCnt = connTimeoutMsec;
    m_errorNotified = false;
    m_authenticationMethodes = methodes;
    m_hostname = host;
    m_port = port;
    m_username = user;

    setSshState(SshState::SocketConnection);
    emit sshEvent();
    return 0;
}

bool SshClient::waitForState(SshState state)
{
    if(sshState() == state) return true;
    QEventLoop wait(this);
    QObject::connect(this, &SshClient::sshStateChanged, &wait, &QEventLoop::quit);
    qCDebug(sshclient) << m_name << "Wait for state " << state << ", current state is " << m_sshState;
    while(sshState() != SshState::Error && sshState() != state)
    {
        wait.exec();
    }
    return sshState() == state;
}


void SshClient::disconnectFromHost()
{
    qCDebug(sshclient) << m_name << ": disconnectFromHost(): state is " << m_sshState << " and channel size is " << m_channels.size();
    if(m_sshState == SshState::Unconnected)
        return;

    if(m_sshState >= SshState::DisconnectingChannel && m_sshState <= SshState::FreeSession)
        return;
    m_keepalive.stop();
    if(m_sshState == SshState::Error)
    {
        emit sshEvent();
        return;
    }

    if(m_channels.size() == 0)
    {
        setSshState(DisconnectingSession);
    }
    else
    {
        setSshState(DisconnectingChannel);
    }

    emit sshEvent();
    return;
}

void SshClient::resetError()
{
    waitForState(Unconnected);
    if(sshState() == Error)
        setSshState(Unconnected);
}


void SshClient::setPassphrase(const QString & pass)
{
    m_passphrase = pass;
}

void SshClient::setKeys(const QString &publicKey, const QString &privateKey)
{
    m_publicKey  = publicKey;
    m_privateKey = privateKey;
}

void SshClient::setKeyFiles(const QString &publicKey, const QString &privateKey)
{
    m_publicKeyFile = publicKey;
    m_privateKeyFile = privateKey;
}

bool SshClient::saveKnownHosts(const QString & file)
{
    QSaveFile output(file);
    if(!output.open(QIODevice::WriteOnly))
        return false;
    libssh2_knownhost *previous = nullptr;
    libssh2_knownhost *entry = nullptr;
    int result;
    while((result = libssh2_knownhost_get(m_knownHosts, &entry, previous)) == 0)
    {
        size_t size = 0;
        int rc = libssh2_knownhost_writeline(m_knownHosts, entry, nullptr, 0, &size, LIBSSH2_KNOWNHOST_FILE_OPENSSH);
        if(rc != LIBSSH2_ERROR_BUFFER_TOO_SMALL)
            return false;
        QByteArray line(static_cast<qsizetype>(size + 1), Qt::Uninitialized);
        rc = libssh2_knownhost_writeline(m_knownHosts, entry, line.data(), line.size(), &size, LIBSSH2_KNOWNHOST_FILE_OPENSSH);
        if(rc != 0 || output.write(line.constData(), static_cast<qint64>(size)) != static_cast<qint64>(size))
            return false;
        previous = entry;
    }
    return result == 1 && output.commit();
}

void SshClient::setKownHostFile(const QString &file)
{
    m_knowhostFiles = file;
}

bool SshClient::addKnownHost(const QString & hostname,const SshKey & key)
{
    bool ret;
    int typemask = LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW;
    switch (key.type)
    {
        case SshKey::Dss:
            typemask |= LIBSSH2_KNOWNHOST_KEY_SSHDSS;
            break;
        case SshKey::Rsa:
            typemask |= LIBSSH2_KNOWNHOST_KEY_SSHRSA;
            break;
        case SshKey::UnknownType:
            return false;
    }
    ret = (libssh2_knownhost_add(m_knownHosts, qPrintable(hostname), nullptr, key.key.data(), static_cast<size_t>(key.key.size()), typemask, nullptr) == 0);
    return ret;
}

QString SshClient::banner()
{
    return QString(libssh2_session_banner_get(m_session));
}

void SshClient::_sendKeepAlive()
{
    int keepalive = 0;
    if(m_session && m_sshState == SshState::Ready)
    {
        int ret = libssh2_keepalive_send(m_session, &keepalive);
        if(ret < 0 && ret != LIBSSH2_ERROR_EAGAIN)
        {
            qCWarning(sshclient) << m_name << ": Connection I/O error !!!";
            setSSHErrorString("Connection I/O error !!!");
            setSshState(SshState::Error);
            emit sshEvent();
        }
        else if(((QDateTime::currentMSecsSinceEpoch() - m_lastProofOfLive) / 1000) > (MAX_LOST_KEEP_ALIVE * KEEP_ALIVE_INTERVAL))
        {
            qCWarning(sshclient) << m_name << ": Connection lost !!!";
            setSshState(SshState::Error);
            setSSHErrorString("Connection lost !!!");
            emit sshEvent();
        }
        else
        {
            keepalive -= 1;
            if(keepalive < 2) keepalive = 2;
            m_keepalive.start(keepalive * 1000);
        }
    }
}


SshClient::SshState SshClient::sshState() const
{
    return m_sshState;
}

void SshClient::setSshState(const SshState &sshState)
{
    if(m_sshState != sshState)
    {
        qCDebug(sshclient) << m_name << ": Change state " <<  m_sshState << " to " << sshState;
        m_sshState = sshState;
        emit sshStateChanged(m_sshState);
    }
}


void SshClient::setName(const QString &name)
{
    m_name = name;
}

/* New implementation */
void SshClient::_connection_socketTimeout()
{
    m_connectionTimeout.stop();
    m_socket.disconnectFromHost();
    qCWarning(sshclient) << m_name << ": ssh socket connection timeout";
    setSSHErrorString("SSH socket connection timeout");
    setSshState(SshState::Error);
    emit sshEvent();
}

void SshClient::_connection_socketError()
{
    if(m_socket.error() == QAbstractSocket::RemoteHostClosedError
            && (m_sshState == SshState::DisconnectingSession || m_sshState == SshState::FreeSession))
        return;
    qCWarning(sshclient) << m_name << ": ssh socket connection error:" << m_sshState;
    setSSHErrorString(QString("SSH socket connection error: %1").arg(m_sshState));
    setSshState(SshState::Error);
    emit sshEvent();
}

void SshClient::_connection_socketConnected()
{
    qCDebug(sshclient) << m_name << ": ssh socket connected";

    if(m_sshState == SshState::WaitingSocketConnection)
    {
        /* Normal process; socket is connected */
        setSshState(SshState::Initialize);
        emit sshEvent();
    }
    else
    {
        qCWarning(sshclient) << m_name << ": Unknown conenction on socket";
        setSSHErrorString("Unknown conenction on socket");
        setSshState(SshState::Error);
        emit sshEvent();
    }
}

void SshClient::_connection_socketDisconnected()
{
    qCDebug(sshclient) << m_name << ": ssh socket disconnected";
    if(sshState() == DisconnectingSession || sshState() == FreeSession)
    {
        setSshState(FreeSession);
    }
    else if(sshState() != Error && sshState() != Unconnected)
    {
        setSSHErrorString("SSH connection closed unexpectedly");
        setSshState(Error);
    }
    emit sshEvent();
}

void SshClient::_ssh_processEvent()
{
    switch(m_sshState)
    {
        case SshState::Unconnected:
        {
            return;
        }

        case SshState::SocketConnection:
        {
            m_connectionTimeout.start(m_connTimeoutCnt);
            if(m_proxy)
            {
                m_socket.setProxy(*m_proxy);
            }
            else
            {
                m_socket.setProxy(QNetworkProxy::NoProxy);
            }
            m_socket.connectToHost(m_hostname, m_port);
            setSshState(SshState::WaitingSocketConnection);
        }

        SSH2FALLTHROUGH(); case SshState::WaitingSocketConnection:
        {
            return;
        }

        case SshState::Initialize:
        {
            m_session = libssh2_session_init_ex(nullptr, nullptr, nullptr, reinterpret_cast<void *>(&m_socket));
            if(m_session == nullptr)
            {
                qCCritical(sshclient) << m_name << ": libssh error during session init";
                setSSHErrorString(QString("libssh error during session init"));
                setSshState(SshState::Error);
                m_socket.disconnectFromHost();
                return;
            }

            libssh2_session_callback_set(m_session, LIBSSH2_CALLBACK_RECV,reinterpret_cast<void*>(& qt_callback_libssh_recv));
            libssh2_session_callback_set(m_session, LIBSSH2_CALLBACK_SEND,reinterpret_cast<void*>(& qt_callback_libssh_send));
            libssh2_session_set_blocking(m_session, 0);

            m_knownHosts = libssh2_knownhost_init(m_session);
            if(!m_knownHosts)
            {
                setSSHErrorString("Failed to initialize known hosts");
                setSshState(SshState::Error);
                m_socket.disconnectFromHost();
                emit sshEvent();
                return;
            }

            if(!m_knowhostFiles.isEmpty() && QFileInfo::exists(m_knowhostFiles))
            {
                if(libssh2_knownhost_readfile(m_knownHosts, qPrintable(m_knowhostFiles), LIBSSH2_KNOWNHOST_FILE_OPENSSH) < 0)
                {
                    setSSHErrorString("Failed to read known hosts file");
                    setSshState(SshState::Error);
                    m_socket.disconnectFromHost();
                    emit sshEvent();
                    return;
                }
            }

            setSshState(SshState::HandShake);
        }

        SSH2FALLTHROUGH(); case SshState::HandShake:
        {
            int ret = libssh2_session_handshake(m_session, static_cast<int>(m_socket.socketDescriptor()));
            if(ret == LIBSSH2_ERROR_EAGAIN)
            {
                return;
            }
            if(ret != 0)
            {
                QString errStr(sshErrorToString(ret));
                setSSHErrorString(errStr);
                qCCritical(sshclient) << m_name << "Handshake error" << errStr;
                setSshState(SshState::Error);
                m_socket.disconnectFromHost();
                return;
            }

            /* HandShake success, continue autentication */
            size_t len;
            int type;
            const char * fingerprint = libssh2_session_hostkey(m_session, &len, &type);
            if(fingerprint == nullptr)
            {
                qCCritical(sshclient) << m_name << "Fingerprint error";
                setSSHErrorString("Fingerprint error");
                setSshState(SshState::Error);
                m_socket.disconnectFromHost();
                return;
            }

            m_hostKey.hash = QByteArray(libssh2_hostkey_hash(m_session,LIBSSH2_HOSTKEY_HASH_MD5), 16);
            switch (type)
            {
                case LIBSSH2_HOSTKEY_TYPE_RSA:
                    m_hostKey.type=SshKey::Rsa;
                    break;
                case LIBSSH2_HOSTKEY_TYPE_DSS:
                    m_hostKey.type=SshKey::Dss;
                    break;
                default:
                    m_hostKey.type=SshKey::UnknownType;
            }

            m_hostKey.key = QByteArray(fingerprint, static_cast<int>(len));
            int keyType = LIBSSH2_KNOWNHOST_KEY_UNKNOWN;
            switch(type)
            {
                case LIBSSH2_HOSTKEY_TYPE_RSA: keyType = LIBSSH2_KNOWNHOST_KEY_SSHRSA; break;
                case LIBSSH2_HOSTKEY_TYPE_DSS: keyType = LIBSSH2_KNOWNHOST_KEY_SSHDSS; break;
                case LIBSSH2_HOSTKEY_TYPE_ECDSA_256: keyType = LIBSSH2_KNOWNHOST_KEY_ECDSA_256; break;
                case LIBSSH2_HOSTKEY_TYPE_ECDSA_384: keyType = LIBSSH2_KNOWNHOST_KEY_ECDSA_384; break;
                case LIBSSH2_HOSTKEY_TYPE_ECDSA_521: keyType = LIBSSH2_KNOWNHOST_KEY_ECDSA_521; break;
                case LIBSSH2_HOSTKEY_TYPE_ED25519: keyType = LIBSSH2_KNOWNHOST_KEY_ED25519; break;
            }
            const int typeMask = LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW | keyType;
            const QByteArray host = m_hostname.toUtf8();
            const QByteArray knownHost = m_port == 22 ? host : QByteArray("[") + host + "]:" + QByteArray::number(m_port);
            struct libssh2_knownhost *khost = nullptr;
            int check = libssh2_knownhost_check(m_knownHosts, knownHost.constData(), fingerprint, len,
                                                LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW, &khost);
            const int initialCheck = check;
            const QByteArray oldKey = check == LIBSSH2_KNOWNHOST_CHECK_MISMATCH && khost && khost->key
                    ? QByteArray(khost->key) : QByteArray();
            if((check == LIBSSH2_KNOWNHOST_CHECK_NOTFOUND || check == LIBSSH2_KNOWNHOST_CHECK_MISMATCH)
                    && keyType != LIBSSH2_KNOWNHOST_KEY_UNKNOWN)
            {
                const QString digest = QString::fromLatin1(QCryptographicHash::hash(m_hostKey.key, QCryptographicHash::Sha256).toBase64(QByteArray::OmitTrailingEquals));
                bool accepted = false;
                setSshState(SshState::HostKeyVerification);
                QPointer<SshClient> guard(this);
                emit hostKeyVerificationRequired(m_hostname, m_port, "SHA256:" + digest,
                                                 initialCheck == LIBSSH2_KNOWNHOST_CHECK_MISMATCH, &accepted);
                if(!guard)
                    return;
                if(m_sshState != SshState::HostKeyVerification)
                    return;
                if(accepted && !m_knowhostFiles.isEmpty())
                {
                    QLockFile lock(m_knowhostFiles + ".lock");
                    if(lock.tryLock(1000))
                    {
                        LIBSSH2_KNOWNHOSTS *latest = libssh2_knownhost_init(m_session);
                        if(latest && (!QFileInfo::exists(m_knowhostFiles)
                                      || libssh2_knownhost_readfile(latest, qPrintable(m_knowhostFiles), LIBSSH2_KNOWNHOST_FILE_OPENSSH) >= 0))
                        {
                            libssh2_knownhost_free(m_knownHosts);
                            m_knownHosts = latest;
                            check = libssh2_knownhost_check(m_knownHosts, knownHost.constData(), fingerprint, len,
                                                           LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW, &khost);
                            if(check == LIBSSH2_KNOWNHOST_CHECK_MISMATCH
                                    && initialCheck == LIBSSH2_KNOWNHOST_CHECK_MISMATCH
                                    && khost && khost->key && QByteArray(khost->key) == oldKey)
                            {
                                do {
                                    if(!khost || libssh2_knownhost_del(m_knownHosts, khost) != 0)
                                    {
                                        check = LIBSSH2_KNOWNHOST_CHECK_FAILURE;
                                        break;
                                    }
                                    khost = nullptr;
                                    check = libssh2_knownhost_check(m_knownHosts, knownHost.constData(), fingerprint, len,
                                                                  LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW, &khost);
                                } while(check == LIBSSH2_KNOWNHOST_CHECK_MISMATCH);
                            }
                            if(check == LIBSSH2_KNOWNHOST_CHECK_NOTFOUND)
                            {
                                if(libssh2_knownhost_add(m_knownHosts, knownHost.constData(), nullptr, fingerprint, len, typeMask, nullptr) == 0
                                        && saveKnownHosts(m_knowhostFiles))
                                    check = LIBSSH2_KNOWNHOST_CHECK_MATCH;
                                else
                                    check = LIBSSH2_KNOWNHOST_CHECK_FAILURE;
                            }
                            else if(check == LIBSSH2_KNOWNHOST_CHECK_MATCH && initialCheck == LIBSSH2_KNOWNHOST_CHECK_MISMATCH)
                            {
                                if(!saveKnownHosts(m_knowhostFiles))
                                    check = LIBSSH2_KNOWNHOST_CHECK_FAILURE;
                            }
                        }
                        else if(latest)
                            libssh2_knownhost_free(latest);
                    }
                    if(check == LIBSSH2_KNOWNHOST_CHECK_NOTFOUND)
                        setSSHErrorString("Failed to save known hosts file");
                }
                else if(!accepted)
                    setSSHErrorString("Host key was not accepted");
                else
                    setSSHErrorString("Known hosts file is not configured");
            }
            if(check != LIBSSH2_KNOWNHOST_CHECK_MATCH)
            {
                if(check != LIBSSH2_KNOWNHOST_CHECK_NOTFOUND)
                    setSSHErrorString("Host key verification failed or host key changed");
                else if(keyType == LIBSSH2_KNOWNHOST_KEY_UNKNOWN)
                    setSSHErrorString("Unsupported host key type");
                setSshState(SshState::Error);
                m_socket.disconnectFromHost();
                emit sshEvent();
                return;
            }
            setSshState(SshState::GetAuthenticationMethodes);
        }

        SSH2FALLTHROUGH(); case SshState::HostKeyVerification:
        {
            if(m_sshState == SshState::HostKeyVerification)
                return;
        }

        SSH2FALLTHROUGH(); case SshState::GetAuthenticationMethodes:
        {
            if(m_authenticationMethodes.length() == 0)
            {
                QByteArray username = m_username.toLocal8Bit();
                char * alist = nullptr;

                alist = libssh2_userauth_list(m_session, username.data(), static_cast<unsigned int>(username.length()));
                if(alist == nullptr)
                {
                    int ret = libssh2_session_last_error(m_session, nullptr, nullptr, 0);
                    if(ret == LIBSSH2_ERROR_EAGAIN)
                    {
                        return;
                    }
                    QString errStr(sshErrorToString(ret));
                    setSSHErrorString(errStr);
                    qCDebug(sshclient) << m_name << ": Failed to authenticate:" << errStr;
                    setSshState(SshState::Error);
                    m_socket.disconnectFromHost();
                    return;
                }
                qCDebug(sshclient) << m_name << ": ssh start authentication userauth_list: " << alist;

                m_authenticationMethodes = QByteArray(alist).split(',');
            }
            setSshState(SshState::Authentication);
        }

        SSH2FALLTHROUGH(); case SshState::Authentication:
        {
            while(m_authenticationMethodes.length() != 0)
            {
                if(m_authenticationMethodes.first() == "publickey")
                {
                    int ret = 0;
                    if(!m_privateKeyFile.isEmpty())
                    {
                        QByteArray username = m_username.toLocal8Bit();
#ifdef Q_OS_WIN
                        QFile privateFile(m_privateKeyFile);
                        QFile publicFile(m_publicKeyFile);
                        QByteArray privateKey;
                        QByteArray publicKey;
                        bool keysRead = privateFile.open(QIODevice::ReadOnly);
                        if(keysRead) {
                            privateKey = privateFile.readAll();
                            keysRead = privateFile.error() == QFileDevice::NoError;
                        }
                        if(!keysRead) {
                            qCWarning(sshclient) << m_name << ": Unable to read private key file:"
                                                 << privateFile.errorString();
                        }
                        if(keysRead && !m_publicKeyFile.isEmpty()) {
                            keysRead = publicFile.open(QIODevice::ReadOnly);
                            if(keysRead) {
                                publicKey = publicFile.readAll();
                                keysRead = publicFile.error() == QFileDevice::NoError;
                            }
                            if(!keysRead) {
                                qCWarning(sshclient) << m_name << ": Unable to read public key file:"
                                                     << publicFile.errorString();
                            }
                        }
                        QByteArray passphrase = m_passphrase.toLocal8Bit();
                        ret = keysRead
                            ? libssh2_userauth_publickey_frommemory(
                                  m_session, username.constData(), static_cast<size_t>(username.size()),
                                  m_publicKeyFile.isEmpty() ? nullptr : publicKey.constData(),
                                  static_cast<size_t>(publicKey.size()), privateKey.constData(),
                                  static_cast<size_t>(privateKey.size()), passphrase.constData())
                            : LIBSSH2_ERROR_FILE;
                        privateKey.fill('\0');
                        passphrase.fill('\0');
#else
                        QByteArray publicKey = m_publicKeyFile.toLocal8Bit();
                        QByteArray privateKey = m_privateKeyFile.toLocal8Bit();
                        QByteArray passphrase = m_passphrase.toLocal8Bit();
                        const char *publicKeyPtr = m_publicKeyFile.isEmpty() ? nullptr : publicKey.constData();
                        const char *passphrasePtr = m_passphrase.isEmpty() ? nullptr : passphrase.constData();
                        ret = libssh2_userauth_publickey_fromfile_ex(
                                    m_session,
                                    username.constData(),
                                    static_cast<unsigned int>(username.length()),
                                    publicKeyPtr,
                                    privateKey.constData(),
                                    passphrasePtr);
#endif
                    }
                    else
                    {
                        ret = libssh2_userauth_publickey_frommemory(
                                        m_session,
                                        m_username.toStdString().c_str(),
                                        static_cast<size_t>(m_username.length()),
                                        m_publicKey.toStdString().c_str(),
                                        static_cast<size_t>(m_publicKey.length()),
                                        m_privateKey.toStdString().c_str(),
                                        static_cast<size_t>(m_privateKey.length()),
                                        m_passphrase.toStdString().c_str()
                                );
                    }
                    if(ret == LIBSSH2_ERROR_EAGAIN)
                    {
                        return;
                    }
                    if(ret < 0)
                    {
                        QString errStr(sshErrorToString(ret));
                        setSSHErrorString(errStr);
                        qCWarning(sshclient) << m_name << ": Authentication with publickey failed:" << errStr;
                        m_authenticationMethodes.removeFirst();
                        continue;
                    }
                    if(ret == 0)
                    {
                        qCDebug(sshclient) << m_name << ": Authenticated with publickey";
                        setSshState(SshState::Ready);
                        break;
                    }
                }

                if(m_authenticationMethodes.first() == "password")
                {
                    QByteArray username = m_username.toUtf8();
                    QByteArray passphrase = m_passphrase.toUtf8();

                    int ret = libssh2_userauth_password_ex(m_session,
                                                             username.data(),
                                                             static_cast<unsigned int>(username.length()),
                                                             passphrase.data(),
                                                             static_cast<unsigned int>(passphrase.length()), nullptr);
                    if(ret == LIBSSH2_ERROR_EAGAIN)
                    {
                        return;
                    }
                    if(ret < 0)
                    {
                        qCWarning(sshclient) << m_name << ": Authentication with password failed";
                        m_authenticationMethodes.removeFirst();
                        continue;
                    }
                    if(ret == 0)
                    {
                        qCDebug(sshclient) << m_name << ": Authenticated with password";
                        emit channelsChanged(m_channels.count());
                        setSshState(SshState::Ready);
                        break;
                    }
                }

                m_authenticationMethodes.pop_front();
            }
            if(libssh2_userauth_authenticated(m_session))
            {
                qCDebug(sshclient) << m_name << ": Connected and authenticated";
                m_connectionTimeout.stop();
                m_lastProofOfLive = QDateTime::currentMSecsSinceEpoch();
                m_keepalive.setSingleShot(true);
                m_keepalive.start(1000);
                libssh2_keepalive_config(m_session, 1, KEEP_ALIVE_INTERVAL);
                setSshState(SshState::Ready);
                emit sshReady();
            }
            else
            {
                qCWarning(sshclient) << m_name << ": Authentication failed";
                m_socket.disconnectFromHost();
                setSSHErrorString("Authentication failed");
                setSshState(SshState::Error);
                emit sshEvent();
                return;
            }
            SSH2FALLTHROUGH();
        }

        case SshState::Ready:
        {
            const char *encryption_method = libssh2_session_methods(m_session, LIBSSH2_METHOD_CRYPT_CS);
            if (encryption_method) {
                m_encryptionMethod = QString(encryption_method);
                if(m_encryptionMethod == "rijndael-cbc@lysator.liu.se") {
                    m_encryptionMethod = "aes256-cbc";
                } else {
                    m_encryptionMethod.remove("@openssh.com");
                }
            }
            emit sshDataReceived();
            return;
        }

        case SshState::DisconnectingChannel:
        {
            /* Close all Opened Channels */
            if(m_channels.size() > 0)
            {
                qCDebug(sshclient) << m_name << ": DisconnectingChannel, there is still " << m_channels.size() << "connections:";
                const auto channels = m_channels;
                for(SshChannel* ch: channels)
                {
                    qCDebug(sshclient) << m_name << "\t" << ch->name();
                    ch->close();
                }
            }
            else
            {
                setSshState(DisconnectingSession);
                emit sshEvent();
            }
            break;
        }

        case SshState::DisconnectingSession:
        {
            if(!m_session) {
                m_socket.disconnectFromHost();
                setSshState(FreeSession);
            } else {
                int ret = libssh2_session_disconnect_ex(m_session, SSH_DISCONNECT_BY_APPLICATION, "good bye!", "");
                if(ret == LIBSSH2_ERROR_EAGAIN)
                {
                    return;
                }
                if(m_socket.state() == QAbstractSocket::ConnectedState)
                {
                    qCDebug(sshclient) << m_name << ": Ask for main socket disconnection";
                    m_socket.disconnectFromHost();
                    return;
                }
                else
                {
                    qCDebug(sshclient) << m_name << ": Socket state is " << m_socket.state();
                    if(m_socket.state() == QAbstractSocket::UnconnectedState)
                    {
                        qCDebug(sshclient) << m_name << ": Socket state is " << m_socket.state();
                        setSshState(FreeSession);
                    }
                    else
                    {
                        return;
                    }
                }
            }
        }

        SSH2FALLTHROUGH(); case SshState::FreeSession:
        {
            m_keepalive.stop();
            m_connectionTimeout.stop();
            if(!releaseSession())
            {
                QTimer::singleShot(10, this, &SshClient::_ssh_processEvent);
                return;
            }
            setSshState(Unconnected);
            emit sshDisconnected();
            break;
        }

        case SshState::Error:
        {
            m_keepalive.stop();
            m_connectionTimeout.stop();
            if(m_socket.state() != QAbstractSocket::UnconnectedState)
            {
                m_socket.abort();
            }
            if(!releaseSession())
            {
                QTimer::singleShot(10, this, &SshClient::_ssh_processEvent);
                return;
            }
            qCWarning(sshclient) << m_name << ": ssh socket connection error";
            if(!m_errorNotified)
            {
                m_errorNotified = true;
                emit sshError();
            }
            return;
        }
    }
}

void SshClient::_channel_free()
{
    QObject *obj = QObject::sender();
    SshChannel *connection = qobject_cast<SshChannel*>(obj);
    if(connection)
    {
        if(connection->channelState() == SshChannel::ChannelState::Free)
        {
            qCDebug(sshclient) << "Channel " << connection->name() << " is FREE";
            m_channels.removeAll(connection);
            connection->deleteLater();
            emit channelsChanged(m_channels.count());

            if(sshState() == SshState::DisconnectingChannel && m_channels.size() == 0)
            {
                qCDebug(sshclient) << m_name << ": no more channel registered";

                /* Stop keepalive */
                m_keepalive.stop();

                setSshState(SshState::DisconnectingSession);
            }
            emit sshEvent();
        }
    }
}
