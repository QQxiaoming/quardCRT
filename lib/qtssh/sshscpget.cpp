#include "sshscpget.h"
#include "sshclient.h"
#include <QFileInfo>
#include <qdebug.h>

#ifndef PAGE_SIZE
#define PAGE_SIZE (4*1024)
#endif

Q_LOGGING_CATEGORY(logscpget, "ssh.scpget", QtWarningMsg)

SshScpGet::SshScpGet(const QString &name, SshClient *client):
    SshChannel(name, client)
{
}

SshScpGet::~SshScpGet()
{
    qCDebug(logscpget) << "free Channel:" << m_name;
}

void SshScpGet::close()
{
    if(channelState() == ChannelState::Free)
        return;
    if(channelState() < ChannelState::Close || channelState() == ChannelState::Error)
        setChannelState(ChannelState::Close);
    sshDataReceived();
}

void SshScpGet::finishTransfer()
{
    if(m_file.isOpen())
    {
        if(m_error)
            m_file.cancelWriting();
        else if(!m_file.commit())
        {
            m_error = true;
            qCWarning(logscpget) << "Can't commit destination file:" << m_file.errorString();
        }
    }
    m_sshChannel = nullptr;
    QObject::disconnect(m_sshClient, &SshClient::sshDataReceived, this, &SshScpGet::sshDataReceived);
    setChannelState(ChannelState::Free);
    if(m_error)
        emit failed();
    else
        emit finished();
}


void SshScpGet::get(const QString &source, const QString &dest)
{
    m_source = source;
    m_dest = dest;
    setChannelState(ChannelState::Openning);
    sshDataReceived();
}


void SshScpGet::sshDataReceived()
{
    qCDebug(logscpget) << "Channel "<< m_name << "State:" << channelState();
    switch(channelState())
    {
        case Openning:
        {
            if ( ! m_sshClient->takeChannelCreationMutex(this) )
            {
                return;
            }
            m_sshChannel = libssh2_scp_recv2(m_sshClient->session(), qPrintable(m_source), &m_fileinfo);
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
                qCWarning(logscpget) << "Channel session open failed";
                finishTransfer();
                return;
            }
            qCDebug(logscpget) << "Channel session opened";
            setChannelState(ChannelState::Exec);
        }

        SSH2FALLTHROUGH(); case Exec:
        {
            m_file.setFileName(m_dest);
            if(!m_file.open(QIODevice::WriteOnly))
            {
                if(!m_error)
                {
                    m_error = true;
                    qCWarning(logscpget) << "Can't open destination file";
                }
                setChannelState(ChannelState::Close);
                sshDataReceived();
                return;
            }

            setChannelState(ChannelState::Ready);
            /* OK, next step */
        }

        SSH2FALLTHROUGH(); case Ready:
        {
            while(m_got < m_fileinfo.st_size)
            {
                char mem[PAGE_SIZE];
                int amount=sizeof(mem);

                if((m_fileinfo.st_size - m_got) < amount) {
                    amount = static_cast<int>(m_fileinfo.st_size - m_got);
                }


                ssize_t retsz = libssh2_channel_read_ex(m_sshChannel, 0, mem, static_cast<size_t>(amount));
                if(retsz == LIBSSH2_ERROR_EAGAIN)
                {
                    return;
                }

                if(retsz < 0)
                {
                    if(!m_error)
                    {
                        QString errStr(sshErrorToString(static_cast<int>(retsz)));
                        sshClient()->setSSHErrorString(errStr);
                        m_error = true;
                        qCWarning(logscpget) << "Can't read result (" << errStr << ")";
                    }
                    setChannelState(ChannelState::Close);
                    sshDataReceived();
                    return;
                }
                if(retsz == 0)
                {
                    if(libssh2_channel_eof(m_sshChannel))
                    {
                        m_error = true;
                        qCWarning(logscpget) << "SCP stream ended before the expected file size";
                        setChannelState(ChannelState::Close);
                        sshDataReceived();
                    }
                    return;
                }

                if(m_file.write(mem, retsz) != retsz)
                {
                    m_error = true;
                    qCWarning(logscpget) << "Can't write destination file" << m_file.errorString();
                    setChannelState(ChannelState::Close);
                    sshDataReceived();
                    return;
                }
                m_got += retsz;
                emit progress(m_got, m_fileinfo.st_size);
                if(channelState() != ChannelState::Ready)
                    return;
            }
            if(!m_statusReceived)
            {
                const ssize_t ret = libssh2_channel_read_ex(m_sshChannel, 0, &m_status, 1);
                if(ret == LIBSSH2_ERROR_EAGAIN || (ret == 0 && !libssh2_channel_eof(m_sshChannel)))
                    return;
                if(ret != 1 || m_status != 0)
                {
                    m_error = true;
                    qCWarning(logscpget) << "Invalid SCP completion status:" << ret << m_status;
                    close();
                    return;
                }
                m_statusReceived = true;
            }
            const ssize_t ret = libssh2_channel_write_ex(m_sshChannel, 0, &m_status, 1);
            if(ret == LIBSSH2_ERROR_EAGAIN || ret == 0)
                return;
            if(ret != 1)
            {
                m_error = true;
                qCWarning(logscpget) << "Can't acknowledge SCP completion:" << ret;
            }
            else
                m_ackSent = true;
            setChannelState(ChannelState::Close);
        }

        SSH2FALLTHROUGH(); case Close:
        {
            if(m_got != m_fileinfo.st_size || !m_ackSent)
            {
                m_error = true;
                qCWarning(logscpget) << m_name << "Transfer not completed";
            }

            qCDebug(logscpget) << m_name << "closeChannel";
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
                    qCWarning(logscpget) << "Failed to channel_close: " << errStr;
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
            qCDebug(logscpget) << "free Channel:" << m_name;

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
                    qCWarning(logscpget) << "Failed to free channel: " << errStr;
                }
            }
            finishTransfer();
            return;
        }

        case Free:
        {
            qCDebug(logscpget) << "Channel" << m_name << "is free";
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
