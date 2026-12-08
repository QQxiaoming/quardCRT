#include "sshsftp.h"
#include "sshclient.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QPointer>
#include <QCryptographicHash>
#include "sshsftpcommandsend.h"
#include "sshsftpcommandget.h"
#include "sshsftpcommandreaddir.h"
#include "sshsftpcommandmkdir.h"
#include "sshsftpcommandunlink.h"
#include "sshsftpcommandfileinfo.h"

Q_LOGGING_CATEGORY(logsshsftp, "ssh.sftp", QtWarningMsg)

#define DEBUGCH qCDebug(logsshsftp) << m_name

SshSFtp::SshSFtp(const QString &name, SshClient *client):
    SshChannel(name, client)

{
    QObject::connect(client, &SshClient::sshDataReceived, this, &SshSFtp::sshDataReceived, Qt::QueuedConnection);
    QObject::connect(this, &SshSFtp::sendEvent, this, &SshSFtp::_eventLoop, Qt::QueuedConnection);
}

SshSFtp::~SshSFtp()
{
    DEBUGCH << "Free SshSFtp (destructor)";
}

void SshSFtp::close()
{
    DEBUGCH << "Close SshSFtp asked";
    if(channelState() != ChannelState::Error)
    {
        setChannelState(ChannelState::Close);
    }
    emit sendEvent();
}


QString SshSFtp::send(const QString &source, QString dest)
{
    DEBUGCH << "send(" << source << ", " << dest << ")";
    QFileInfo src(source);
    if(dest.endsWith("/"))
    {
        if(!isDir(dest))
        {
            if(!mkpath(dest))
                return QString();
        }
        dest += src.fileName();
    }

    SshSftpCommandSend cmd(source,dest,*this);
    QPointer<SshSFtp> guard(this);
    connect(&cmd, &SshSftpCommandSend::progress, this, &SshSFtp::progress);
    bool ret = processCmd(&cmd);
    if(!guard)
        return QString();
    disconnect(&cmd, &SshSftpCommandSend::progress, this, &SshSFtp::progress);
    if(ret) {
        m_fileinfo.remove(dest);
        return dest;
    }
    return QString();
}

bool SshSFtp::get(const QString &source, QString dest, bool override)
{
    DEBUGCH << "get(" << source << ", " << dest << ", " << override << ")";
    QFileInfo src(source);
    if(dest.endsWith("/"))
    {
        dest += src.fileName();
    }


    QString original(dest);
    QFile fout(dest);
    if(!override)
    {
        if(fout.exists())
        {
            QString newpath;
            int i = 1;
            do {
                newpath = QString("%1.%2").arg(dest).arg(i);
                fout.setFileName(newpath);
                ++i;
            } while(fout.exists());
            dest = newpath;
        }
    }

    SshSftpCommandGet cmd(fout, source, *this);
    QPointer<SshSFtp> guard(this);
    connect(&cmd, &SshSftpCommandGet::progress, this, &SshSFtp::progress);
    bool ret = processCmd(&cmd);
    if(!guard)
        return false;
    disconnect(&cmd, &SshSftpCommandGet::progress, this, &SshSFtp::progress);
    if(!ret)
        return false;

    /* Remove file if is the same that original */
    if(dest != original)
    {
        QCryptographicHash hash1( QCryptographicHash::Md5 );
        QCryptographicHash hash2( QCryptographicHash::Md5 );
        QFile f1( original );
        QFile f2( dest );
        if(f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly)
                && hash1.addData(&f1) && hash2.addData(&f2)
                && hash1.result() == hash2.result())
        {
            f2.close();
            f2.remove();
        }
    }
    return true;
}

int SshSFtp::mkdir(const QString &dest, int mode)
{
    SshSftpCommandMkdir cmd(dest, mode, *this);
    QPointer<SshSFtp> guard(this);
    DEBUGCH << "mkdir(" << dest << "," << mode << ")";
    const bool ok = processCmd(&cmd);
    DEBUGCH << "mkdir(" << dest << ") = " << ((cmd.error())?("FAIL"):("OK"));
    if(!guard || !ok || cmd.error()) return -1;
    m_fileinfo.remove(dest);
    return 0;
}

QStringList SshSFtp::readdir(const QString &d)
{
    SshSftpCommandReadDir cmd(d, *this);
    DEBUGCH << "readdir(" << d << ")";
    processCmd(&cmd);
    DEBUGCH << "readdir(" << d << ") = " << cmd.result();
    return cmd.result();
}

bool SshSFtp::isDir(const QString &d)
{
    DEBUGCH << "isDir(" << d << ")";
    LIBSSH2_SFTP_ATTRIBUTES fileinfo = getFileInfo(d);
    qCDebug(logsshsftp) << "isDir(" << d << ") = " << LIBSSH2_SFTP_S_ISDIR(fileinfo.permissions);
    return LIBSSH2_SFTP_S_ISDIR(fileinfo.permissions);
}

bool SshSFtp::isFile(const QString &d)
{
    DEBUGCH << "isFile(" << d << ")";
    LIBSSH2_SFTP_ATTRIBUTES fileinfo = getFileInfo(d);
    qCDebug(logsshsftp) << "isFile(" << d << ") = " << LIBSSH2_SFTP_S_ISREG(fileinfo.permissions);
    return LIBSSH2_SFTP_S_ISREG(fileinfo.permissions);
}

bool SshSFtp::mkpath(const QString &dest)
{
    DEBUGCH << "mkpath(" << dest << ")";
    const QString path = QDir::cleanPath(dest);
    if(isDir(path)) return true;
    if(path == "." || path == "/" || path.isEmpty()) return false;
    const int separator = path.lastIndexOf('/');
    const QString parent = separator < 0 ? "." : (separator == 0 ? "/" : path.left(separator));
    if(!mkpath(parent)) return false;
    return mkdir(path) == 0 || isDir(path);
}

bool SshSFtp::unlink(const QString &d)
{
    SshSftpCommandUnlink cmd(d, *this);
    QPointer<SshSFtp> guard(this);
    DEBUGCH << "unlink(" << d << "," << d << ")";
    const bool ok = processCmd(&cmd);
    DEBUGCH << "unlink(" << d << ") = " << ((cmd.error())?("FAIL"):("OK"));
    if(!guard || !ok || cmd.error()) return false;
    m_fileinfo.remove(d);
    return true;
}

quint64 SshSFtp::filesize(const QString &d)
{
    DEBUGCH << "filesize(" << d << ")";
    return getFileInfo(d).filesize;
}

void SshSFtp::sshDataReceived()
{
    // Nothing to do
    _eventLoop();
}

void SshSFtp::_eventLoop()
{
    switch(channelState())
    {
        case Openning:
        {
            if ( ! m_sshClient->takeChannelCreationMutex(this) )
            {
                return;
            }
            m_sftpSession = libssh2_sftp_init(m_sshClient->session());
            m_sshClient->releaseChannelCreationMutex(this);
            if(m_sftpSession == nullptr)
            {
                char *emsg;
                int size;
                int ret = libssh2_session_last_error(m_sshClient->session(), &emsg, &size, 0);
                if(ret == LIBSSH2_ERROR_EAGAIN)
                {
                    return;
                }
                if(!m_error)
                {
                    qCWarning(logsshsftp) << "Create sftp session failed " << QString(emsg);
                    m_error = true;
                }
                m_errMsg << QString::fromUtf8(emsg, size);
                setChannelState(ChannelState::Error);
                qCWarning(logsshsftp) << "Channel session open failed";
                return;
            }
            DEBUGCH << "Channel session opened";
            setChannelState(ChannelState::Exec);
        }

        SSH2FALLTHROUGH(); case Exec:
        {
            setChannelState(ChannelState::Ready);
        }


        SSH2FALLTHROUGH(); case Ready:
        {
            if(m_currentCmd == nullptr && m_cmd.size() > 0)
            {
                m_currentCmd = m_cmd.first();
                DEBUGCH << "Start process next command:" << m_currentCmd->name();
                m_cmd.pop_front();
            }
            if(m_currentCmd)
            {
                DEBUGCH << "Continue process current command:" << m_currentCmd->name();
                const auto previousState = m_currentCmd->state();
                m_currentCmd->process();
                if(m_currentCmd->state() == SshSftpCommand::CommandState::Terminate || m_currentCmd->state() == SshSftpCommand::CommandState::Error)
                {
                    DEBUGCH << "Finish process command:" << m_currentCmd->name();
                    if (m_currentCmd->state() == SshSftpCommand::CommandState::Error)
                    {
                        if (m_currentCmd->errMsg().size() > 0)
                            m_errMsg.append(m_currentCmd->errMsg());
                        m_error = true;
                    }
                    m_currentCmd = nullptr;
                    emit cmdEvent();
                    emit sendEvent();
                }
                else if(m_currentCmd->state() != previousState)
                {
                    emit sendEvent();
                }
            }
            break;
        }

        case Close:
        {
            DEBUGCH << "closeChannel";
            if(libssh2_sftp_shutdown(m_sftpSession) != 0)
            {
                return;
            }
            setChannelState(ChannelState::WaitClose);
        }

        SSH2FALLTHROUGH(); case WaitClose:
        {
            setChannelState(ChannelState::Freeing);
        }

        SSH2FALLTHROUGH(); case Freeing:
        {
            DEBUGCH << "free Channel";
            setChannelState(ChannelState::Free);
            QObject::disconnect(m_sshClient, &SshClient::sshDataReceived, this, &SshSFtp::sshDataReceived);
            return;
        }

        case Free:
        {
            DEBUGCH << "Channel is free";
            return;
        }

        case Error:
        {
            DEBUGCH << "Channel is in error state";
            setChannelState(Free);
            return;
        }
    }
}

LIBSSH2_SFTP *SshSFtp::getSftpSession() const
{
    return m_sftpSession;
}

bool SshSFtp::processCmd(SshSftpCommand *cmd)
{
    QEventLoop wait;
    QPointer<SshSFtp> guard(this);
    QObject::connect(this, &SshSFtp::stateChanged, &wait, &QEventLoop::quit);
    QObject::connect(this, &SshSFtp::cmdEvent, &wait, &QEventLoop::quit);
    QObject::connect(this, &QObject::destroyed, &wait, &QEventLoop::quit);

    m_cmd.push_back(cmd);
    emit sendEvent();
    while(guard && channelState() <= ChannelState::Ready && cmd->state() != SshSftpCommand::CommandState::Terminate && cmd->state() != SshSftpCommand::CommandState::Error)
    {
        wait.exec();
    }
    if(!guard)
        return false;
    m_cmd.removeAll(cmd);
    if(m_currentCmd == cmd)
        m_currentCmd = nullptr;
    return (cmd->state() == SshSftpCommand::CommandState::Terminate);
}

bool SshSFtp::isError()
{
    return m_error;
}

QStringList SshSFtp::errMsg()
{
    return m_errMsg;
}

LIBSSH2_SFTP_ATTRIBUTES SshSFtp::getFileInfo(const QString &path)
{
    if(!m_fileinfo.contains(path))
    {
        SshSftpCommandFileInfo cmd(path, *this);
        QPointer<SshSFtp> guard(this);
        DEBUGCH << "fileinfo(" << path << ")";
        const bool ok = processCmd(&cmd);
        DEBUGCH << "fileinfo(" << path << ") = " << ((ok && !cmd.error())?("OK"):("FAIL"));
        if (!guard || !ok || cmd.error())
            return {};
        m_fileinfo[path] = cmd.fileinfo();
    }
    return m_fileinfo[path];
}
