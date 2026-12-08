#include "sshscpsend.h"
#include "sshclient.h"
#include <QFileInfo>
#include <qdebug.h>


Q_LOGGING_CATEGORY(logscpsend, "ssh.scpsend", QtWarningMsg)

SshScpSend::SshScpSend(const QString &name, SshClient *client):
    SshChannel(name, client)
{
}

SshScpSend::~SshScpSend()
{
    qCDebug(logscpsend) << "free Channel:" << m_name;
}

void SshScpSend::close()
{
    if(channelState() == ChannelState::Free)
        return;
    if(channelState() < ChannelState::Close || channelState() == ChannelState::Error)
        setChannelState(ChannelState::Close);
    sshDataReceived();
}

void SshScpSend::finishTransfer()
{
    m_file.close();
    m_sshChannel = nullptr;
    QObject::disconnect(m_sshClient, &SshClient::sshDataReceived, this, &SshScpSend::sshDataReceived);
    setChannelState(ChannelState::Free);
    if(m_error)
        emit failed();
    else
        emit finished();
}


void SshScpSend::send(const QString &source, QString dest)
{
    m_source = source;
    m_dest = dest;
    setChannelState(ChannelState::Openning);
    sshDataReceived();
}

void SshScpSend::sshDataReceived()
{
    qCDebug(logscpsend) << "Channel "<< m_name << "State:" << channelState();
    switch(channelState())
    {
        case Openning:
        {
            if(!m_file.isOpen())
            {
                m_file.setFileName(m_source);
                if(stat(m_source.toStdString().c_str(), &m_fileinfo) != 0
                        || !m_file.open(QIODevice::ReadOnly))
                {
                    m_error = true;
                    qCWarning(logscpsend) << "Can't open source file" << m_source << m_file.errorString();
                    finishTransfer();
                    return;
                }
            }
            if ( ! m_sshClient->takeChannelCreationMutex(this) )
            {
                return;
            }
            m_sshChannel = libssh2_scp_send64(m_sshClient->session(), m_dest.toStdString().c_str(), m_fileinfo.st_mode & 0777, m_fileinfo.st_size, 0, 0);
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
                }
                qCWarning(logscpsend) << "Channel session open failed";
                finishTransfer();
                return;
            }
            qCDebug(logscpsend) << "Channel session opened";
            setChannelState(ChannelState::Exec);
        }

        SSH2FALLTHROUGH(); case Exec:
        {
            setChannelState(ChannelState::Ready);
            /* OK, next step */
        }

        SSH2FALLTHROUGH(); case Ready:
        {
            while(m_dataInBuf != 0 || !m_file.atEnd())
            {
                if(m_dataInBuf == 0)
                {
                    m_dataInBuf = m_file.read(m_buffer, PAGE_SIZE);
                    if(m_dataInBuf <= 0)
                    {
                        m_error = true;
                        qCWarning(logscpsend) << "Can't read source file" << m_file.errorString();
                        setChannelState(ChannelState::Close);
                        sshDataReceived();
                        return;
                    }
                }

                ssize_t retsz = libssh2_channel_write_ex(m_sshChannel, 0, m_buffer + m_offset, static_cast<size_t>(m_dataInBuf - m_offset));
                if(retsz == LIBSSH2_ERROR_EAGAIN)
                {
                    return;
                }
                if(retsz == 0)
                    return;

                if(retsz < 0)
                {
                    if(!m_error)
                    {                    
                        QString errStr(sshErrorToString(static_cast<int>(retsz)));
                        sshClient()->setSSHErrorString(errStr);
                        m_error = true;
                        qCWarning(logscpsend) << "Can't write result (" << errStr << ")";
                    }
                    setChannelState(ChannelState::Close);
                    sshDataReceived();
                    return;
                }

                m_sent += retsz;
                m_offset += retsz;
                if(m_offset == m_dataInBuf)
                {
                    m_dataInBuf = 0;
                    m_offset = 0;
                }
                emit progress(m_sent, m_file.size());
                if(channelState() != ChannelState::Ready)
                    return;
            }
            if(!m_statusSent)
            {
                const ssize_t ret = libssh2_channel_write_ex(m_sshChannel, 0, &m_status, 1);
                if(ret == LIBSSH2_ERROR_EAGAIN || ret == 0)
                    return;
                if(ret != 1)
                {
                    m_error = true;
                    qCWarning(logscpsend) << "Can't send SCP completion status:" << ret;
                    close();
                    return;
                }
                m_statusSent = true;
            }
            char acknowledgement = 0;
            const ssize_t ret = libssh2_channel_read_ex(m_sshChannel, 0, &acknowledgement, 1);
            if(ret == LIBSSH2_ERROR_EAGAIN || (ret == 0 && !libssh2_channel_eof(m_sshChannel)))
                return;
            if(ret != 1 || acknowledgement != 0)
            {
                m_error = true;
                qCWarning(logscpsend) << "SCP completion was not acknowledged:" << ret << acknowledgement;
            }
            else
                m_acknowledged = true;
            setChannelState(ChannelState::Close);
        }

        SSH2FALLTHROUGH(); case Close:
        {
            m_file.close();
            if(m_sent != m_fileinfo.st_size || !m_acknowledged)
            {
                m_error = true;
                qCWarning(logscpsend) << m_name << "Transfer not completed";
            }

            qCDebug(logscpsend) << m_name << "closeChannel";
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
                    qCWarning(logscpsend) << "Failed to channel_close: " << errStr;
                }
            }
            setChannelState(ChannelState::Freeing);
        }

        SSH2FALLTHROUGH(); case WaitClose:
        {
            setChannelState(ChannelState::Freeing);
        }

        SSH2FALLTHROUGH(); case Freeing:
        {
            qCDebug(logscpsend) << "free Channel:" << m_name;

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
                    qCWarning(logscpsend) << "Failed to free channel: " << errStr;
                }
            }
            finishTransfer();
            return;
        }

        case Free:
        {
            qCDebug(logscpsend) << "Channel" << m_name << "is free";
            return;
        }

        case Error:
        {
            m_error = true;
            close();
            return;
        }
    }
}
