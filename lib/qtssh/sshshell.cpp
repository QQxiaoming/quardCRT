#include "sshshell.h"
#include "sshclient.h"
#include <QTimer>
#include <QEventLoop>

Q_LOGGING_CATEGORY(logsshshell, "ssh.shell", QtWarningMsg)

SshShell::SshShell(const QString &name, SshClient *client)
    : SshChannel(name, client)
{
}

SshShell::~SshShell()
{
    qCDebug(sshchannel) << "free Channel:" << m_name;
}

void SshShell::close()
{
    if(channelState() == ChannelState::Free)
        return;
    if(channelState() < ChannelState::Close || channelState() == ChannelState::Error)
        setChannelState(ChannelState::Close);
    sshDataReceived();
}

int SshShell::sendData(const char *data, int size) {
    if(channelState() >= ChannelState::Close) {
        qCWarning(logsshshell) << "Can't send data on a closed shell";
        return 0;
    }
    if(size <= 0)
        return 0;
    m_pendingData.enqueue(QByteArray(data, size));
    if(channelState() != ChannelState::Ready)
        return size;
    return flushPendingData() ? size : 0;
}

bool SshShell::flushPendingData()
{
    while(!m_pendingData.isEmpty())
    {
        const QByteArray &data = m_pendingData.head();
        const ssize_t retsz = libssh2_channel_write_ex(m_sshChannel, 0, data.constData() + m_pendingOffset, data.size() - m_pendingOffset);
        if(retsz == LIBSSH2_ERROR_EAGAIN || retsz == 0)
            return true;
        if(retsz < 0)
        {
            if(!m_error)
            {
                QString errStr(sshErrorToString(static_cast<int>(retsz)));
                sshClient()->setSSHErrorString(errStr);
                m_error = true;
                m_errMsg << QString("Can't write data (%1)").arg(errStr);
                emit failed();
                qCWarning(logsshprocess) << "Can't write data (" << errStr << ")";
            }
            setChannelState(ChannelState::Close);
            sshDataReceived();
            return false;
        }
        m_pendingOffset += retsz;
        if(m_pendingOffset == data.size())
        {
            m_pendingData.dequeue();
            m_pendingOffset = 0;
        }
    }
    return true;
}

void SshShell::resize(int cols, int rows)
{
    if(channelState() != ChannelState::Ready) {
        return;
    }
    if(m_sshChannel == nullptr) {
        return;
    }
    m_cols = cols;
    m_rows = rows;
    int ret = libssh2_channel_request_pty_size_ex(m_sshChannel, cols, rows, 0, 0);
    if(ret == LIBSSH2_ERROR_EAGAIN)
    {
        return;
    }
    if(ret != 0)
    {
        if(!m_error)
        {
            m_error = true;
            m_errMsg << QString("Failed to resize pty: %1").arg(ret);
            emit failed();
            qCWarning(logsshprocess) << "Failed to resize pty" << ret;
        }
        setChannelState(ChannelState::Close);
        sshDataReceived();
        return;
    }
}

QStringList SshShell::errMsg()
{
    return m_errMsg;
}

bool SshShell::isError()
{
    return m_error;
}

void SshShell::sshDataReceived()
{
    qCDebug(logsshprocess) << "Channel "<< m_name << "State:" << channelState();
    switch(channelState())
    {
        case Openning:
        {
            if ( ! m_sshClient->takeChannelCreationMutex(this) )
            {
                return;
            }
            m_sshChannel = libssh2_channel_open_ex(m_sshClient->session(), "session", sizeof("session") - 1, LIBSSH2_CHANNEL_WINDOW_DEFAULT, LIBSSH2_CHANNEL_PACKET_DEFAULT, nullptr, 0);
            m_sshClient->releaseChannelCreationMutex(this);
            if (m_sshChannel == nullptr)
            {
                int ret = libssh2_session_last_error(m_sshClient->session(), nullptr, nullptr, 0);
                if(ret == LIBSSH2_ERROR_EAGAIN)
                {
                    return;
                }
                if(!m_error)
                {
                    m_error = true;
                    m_errMsg << QString("Channel session open failed: %1").arg(ret);
                    emit failed();
                }
                setChannelState(ChannelState::Error);
                qCWarning(logsshprocess) << "Channel session open failed";
                return;
            }
            qCDebug(logsshprocess) << "Channel session opened";
            setChannelState(ChannelState::Exec);
        }

        SSH2FALLTHROUGH(); case Exec:
        {
            if(!m_pty) {
                int ret = libssh2_channel_request_pty_ex(m_sshChannel, "xterm", sizeof("xterm") - 1, nullptr, 0, m_cols, m_rows, 0, 0);
                if (ret == LIBSSH2_ERROR_EAGAIN)
                {
                    return;
                }
                if(ret != 0)
                {
                    if(!m_error)
                    {
                        m_error = true;
                        m_errMsg << QString("Failed to request pty: %1").arg(ret);
                        emit failed();
                        qCWarning(logsshprocess) << "Failed to request pty" << ret;
                    }
                    setChannelState(ChannelState::Close);
                    sshDataReceived();
                    return;
                } else {
                    m_pty = true;
                }
            }
            int ret = libssh2_channel_shell(m_sshChannel);
            if (ret == LIBSSH2_ERROR_EAGAIN)
            {
                return;
            }
            if(ret != 0)
            {
                if(!m_error)
                {
                    m_error = true;
                    m_errMsg << QString("Failed to run shell: %1").arg(ret);
                    emit failed();
                    qCWarning(logsshprocess) << "Failed to run shell" << ret;
                }
                setChannelState(ChannelState::Close);
                sshDataReceived();
                return;
            }
            setChannelState(ChannelState::Ready);
            SSH2FALLTHROUGH();
        }
        case Ready:
        {
            if(!flushPendingData())
                return;
            char buffer[16*1024];
            for(int stream = 0; stream <= 1; ++stream)
            {
                while(true)
                {
                    const ssize_t retsz = libssh2_channel_read_ex(m_sshChannel, stream, buffer, sizeof(buffer));
                    if(retsz == LIBSSH2_ERROR_EAGAIN || retsz == 0)
                        break;
                    if(retsz < 0)
                    {
                        m_error = true;
                        m_errMsg << QString("Can't read data (%1)").arg(sshErrorToString(static_cast<int>(retsz)));
                        emit failed();
                        setChannelState(ChannelState::Close);
                        sshDataReceived();
                        return;
                    }
                    emit readyRead(buffer, static_cast<int>(retsz));
                    if(channelState() != ChannelState::Ready)
                        return;
                }
            }

            if (libssh2_channel_eof(m_sshChannel) == 1)
            {
                m_remoteFinished = true;
                setChannelState(ChannelState::Close);
                sshDataReceived();
            }
            return;
        }
        case Close:
        {
            qCDebug(logsshprocess) << "closeChannel:" << m_name;
            int ret = m_sshChannel ? libssh2_channel_close(m_sshChannel) : 0;
            if(ret == LIBSSH2_ERROR_EAGAIN)
            {
                return;
            }
            if(ret < 0)
            {
                if(!m_error)
                {                    
                    QString errStr(sshErrorToString(ret));
                    sshClient()->setSSHErrorString(errStr);
                    m_error = true;
                    m_errMsg << QString("Failed to channel_close: %1").arg(errStr);
                    emit failed();
                    qCWarning(logsshprocess) << "Failed to channel_close: " << errStr;
                }
            }
            // channel_close already waits for the peer's CLOSE, which need not include EOF.
            setChannelState(ChannelState::Freeing);
        }

        SSH2FALLTHROUGH(); case WaitClose:
        {
            setChannelState(ChannelState::Freeing);
        }

        SSH2FALLTHROUGH(); case Freeing:
        {
            qCDebug(logsshprocess) << "free Channel:" << m_name;

            int ret = m_sshChannel ? libssh2_channel_free(m_sshChannel) : 0;
            if(ret == LIBSSH2_ERROR_EAGAIN)
            {
                return;
            }
            if(ret < 0)
            {
                if(!m_error)
                {                    
                    QString errStr(sshErrorToString(ret));
                    sshClient()->setSSHErrorString(errStr);
                    m_error = true;
                    m_errMsg << QString("Failed to free channel: %1").arg(errStr);
                    emit failed();
                    qCWarning(logsshprocess) << "Failed to free channel: " << errStr;
                }
            }
            m_sshChannel = nullptr;
            m_pendingData.clear();
            m_pendingOffset = 0;
            QObject::disconnect(m_sshClient, &SshClient::sshDataReceived, this, &SshShell::sshDataReceived);
            setChannelState(ChannelState::Free);
            if(m_remoteFinished && !m_error)
                emit finished();
            return;
        }

        case Free:
        {
            qCDebug(logsshprocess) << "Channel" << m_name << "is free";
            return;
        }

        case Error:
        {
            qCDebug(logsshprocess) << "Channel" << m_name << "is in error state";
            close();
            return;
        }
    }
}
