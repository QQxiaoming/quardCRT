#pragma once

#include "sshchannel.h"
#include <QSaveFile>

Q_DECLARE_LOGGING_CATEGORY(logscpget)

class SshScpGet : public SshChannel
{
    Q_OBJECT

protected:
    SshScpGet(const QString &name, SshClient *client);
    friend class SshClient;

public:
    ~SshScpGet() override;
    void close() override;



public slots:
    void get(const QString &source, const QString &dest);
    void sshDataReceived() override;

private:
    QString m_source;
    QString m_dest;
    libssh2_struct_stat m_fileinfo = {};
    libssh2_struct_stat_size m_got = 0;
    LIBSSH2_CHANNEL *m_sshChannel {nullptr};
    bool m_error {false};
    QSaveFile m_file;
    char m_status {0};
    bool m_statusReceived {false};
    bool m_ackSent {false};
    void finishTransfer();

signals:
    void finished();
    void failed();
    void progress(qint64 tx, qint64 total);
};
