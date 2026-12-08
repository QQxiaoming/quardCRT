#include "sshsftpcommandmkdir.h"
#include "sshclient.h"

SshSftpCommandMkdir::SshSftpCommandMkdir(const QString &dir, int mode, SshSFtp &parent)
    : SshSftpCommand(parent)
    , m_dir(dir)
    , m_mode(mode)
{
    setName(QString("mkdir(%1)").arg(dir));
}

bool SshSftpCommandMkdir::error() const
{
    return m_error;
}


void SshSftpCommandMkdir::process()
{
    int res;
    switch(m_state)
    {
    case Openning:
    {
        const QByteArray path = m_dir.toUtf8();
        res = libssh2_sftp_mkdir_ex(
                    sftp().getSftpSession(),
                    path.constData(),
                    static_cast<unsigned int>(path.size()),
                    m_mode
                    );

        if(res < 0)
        {
            if(res == LIBSSH2_ERROR_EAGAIN)
            {
                return;
            }
            m_error = true;
            m_errMsg << "SFTP mkdir error " << QString::number(res);
            qCWarning(logsshsftp) << "SFTP mkdir error " << res;
            setState(CommandState::Error);
            break;
        }
        setState(CommandState::Terminate);
        SSH2FALLTHROUGH();
    }
    case Terminate:
        break;

    case Error:
        break;

    default:
        setState(CommandState::Terminate);
        break;
    }
}
