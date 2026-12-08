/*
 * This file is part of the https://github.com/QQxiaoming/quardCRT.git
 * project.
 *
 * Copyright (C) 2023 Quard <qiaoqm@aliyun.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 */
#ifndef QUICKCONNECTWINDOW_H
#define QUICKCONNECTWINDOW_H

#include <QDialog>
#include <QShowEvent>
#include "passwordedit.h"

namespace Ui {
class QuickConnectWindow;
}

class QuickConnectWindow : public QDialog
{
    Q_OBJECT

public:
    explicit QuickConnectWindow(QWidget *parent = nullptr);
    ~QuickConnectWindow();

    enum QuickConnectType : uint32_t {
        Telnet = 0,
        Serial,
        LocalShell,
        Raw,
        NamePipe,
        SSH2,
        VNC,
    };
    enum SshAuthMethod : int {
        SshAuthPassword = 0,
        SshAuthPublicKey = 1,
    };
    struct QuickConnectData {
        QuickConnectType type;
        struct {
            QString hostname;
            int port;
            int webSocket;
        }TelnetData;
        struct {
            QString portName;
            uint32_t baudRate;
            int dataBits;
            int parity;
            int stopBits;
            bool flowControl;
            bool xEnable;
        }SerialData;
        struct {
            QString command;
        }LocalShellData;
        struct {
            QString hostname;
            int port;
            int mode;
        }RawData;
        struct {
            QString pipeName;
        }NamePipeData;
        struct {
            QString hostname;
            int port;
            QString username;
            QString password;
            QString publicKey;
            QString privateKey;
            QString passphrase;
            int authType;
        }SSH2Data;
        struct {
            QString hostname;
            int port;
            QString password;
        }VNCData;
        bool saveSession;
        bool openInTab;
    };
    void setProtocol(QuickConnectType index);
    void setSaveSession(bool enable);
    void setOpenInTab(bool enable);
    void reset(void);
    void setQuickConnectData(QuickConnectData data);
    void retranslateUi();

signals:
    void sendQuickConnectData(QuickConnectData);

private slots:
    void comboBoxProtocolChanged(int index);
    void buttonBoxAccepted(void);
    void buttonBoxRejected(void);

protected:
    void showEvent(QShowEvent *event);
    void accept() override;

private:
    void updateSshAuthFields();

    Ui::QuickConnectWindow *ui;
    PasswordEdit *lineEditPassword;
    PasswordEdit *lineEditPassphrase;
};

#endif // QUICKCONNECTWINDOW_H
