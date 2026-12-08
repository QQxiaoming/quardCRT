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
#include <QSerialPortInfo>
#include <QFileDialog>
#include <QMessageBox>

#include "quickconnectwindow.h"
#include "ui_quickconnectwindow.h"

QuickConnectWindow::QuickConnectWindow(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::QuickConnectWindow)
{
    ui->setupUi(this);
    lineEditPassword = new PasswordEdit(true,this);
    lineEditPassword->setObjectName("lineEditPassword");
    ui->horizontalLayout_5->addWidget(lineEditPassword);
    lineEditPassphrase = new PasswordEdit(true, this);
    lineEditPassphrase->setObjectName("lineEditPassphrase");
    ui->horizontalLayoutSSHPassphrase->addWidget(lineEditPassphrase);

    setWindowModality(Qt::ApplicationModal);
    setWindowFlags(Qt::Tool);

    qRegisterMetaType<QuickConnectData>("QuickConnectData");
    
    ui->comboBoxProtocol->setCurrentIndex(0);
    comboBoxProtocolChanged(0);

    connect(ui->comboBoxProtocol, &QComboBox::currentIndexChanged, this, &QuickConnectWindow::comboBoxProtocolChanged);
    connect(ui->comboBoxAuthMethod, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
        updateSshAuthFields();
        adjustSize();
    });
    connect(ui->toolButtonBrowsePrivateKey, &QToolButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Private Key"), ui->lineEditPrivateKey->text());
        if(!path.isEmpty()) {
            ui->lineEditPrivateKey->setText(path);
        }
    });
    connect(ui->toolButtonBrowsePublicKey, &QToolButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Public Key"), ui->lineEditPublicKey->text());
        if(!path.isEmpty()) {
            ui->lineEditPublicKey->setText(path);
        }
    });
    connect(ui->pushButtonRefresh, &QPushButton::clicked, this, [this](){
        ui->comboBoxHostname->clear();
        QSerialPortInfo serialPortInfo;
        foreach(serialPortInfo, QSerialPortInfo::availablePorts()) {
            if(serialPortInfo.description().isEmpty()) {
                ui->comboBoxHostname->addItem(serialPortInfo.portName());
            } else {
                ui->comboBoxHostname->addItem(serialPortInfo.portName()+" - "+serialPortInfo.description());
            }
        }
    });

    retranslateUi();
}

void QuickConnectWindow::updateSshAuthFields()
{
    const bool isSsh = ui->comboBoxProtocol->currentIndex() == SSH2;
    const bool usePublicKey = isSsh && ui->comboBoxAuthMethod->currentIndex() == SshAuthPublicKey;
    ui->labelAuthMethod->setVisible(isSsh);
    ui->comboBoxAuthMethod->setVisible(isSsh);
    ui->labelPassword->setVisible(isSsh && !usePublicKey);
    lineEditPassword->setVisible(isSsh && !usePublicKey);
    ui->labelPrivateKey->setVisible(usePublicKey);
    ui->lineEditPrivateKey->setVisible(usePublicKey);
    ui->toolButtonBrowsePrivateKey->setVisible(usePublicKey);
    ui->labelPublicKey->setVisible(usePublicKey);
    ui->lineEditPublicKey->setVisible(usePublicKey);
    ui->toolButtonBrowsePublicKey->setVisible(usePublicKey);
    ui->labelPassphrase->setVisible(usePublicKey);
    lineEditPassphrase->setVisible(usePublicKey);
}

QuickConnectWindow::~QuickConnectWindow()
{
    delete ui;
}

void QuickConnectWindow::setProtocol(QuickConnectType index) {
    ui->comboBoxProtocol->setCurrentIndex((int)index);
}

void QuickConnectWindow::setSaveSession(bool enable) {
    ui->checkBoxSaveSession->setChecked(enable);
}

void QuickConnectWindow::setOpenInTab(bool enable) {
    ui->checkBoxOpenInTab->setChecked(enable);
}

void QuickConnectWindow::comboBoxProtocolChanged(int index)
{
    lineEditPassword->setPasswordShown(false);
    lineEditPassphrase->setPasswordShown(false);
    updateSshAuthFields();
    switch(index) {
        case Telnet: {
            ui->labelHostname->setText(tr("Hostname"));
            ui->labelPort->setText(tr("Port"));
            ui->labelWebSocket->setText(tr("WebSocket"));
            ui->comboBoxHostname->setVisible(false);
            ui->pushButtonRefresh->setVisible(false);
            ui->lineEditHostname->setVisible(true);
            ui->labelPort->setVisible(true);
            ui->spinBoxPort->setVisible(true);
            ui->spinBoxPort->setToolTip("");
            ui->labelWebSocket->setVisible(true);
            ui->comboBoxWebSocket->setVisible(true);
            ui->comboBoxRawMode->setVisible(false);
            ui->labelDataBits->setVisible(false);
            ui->comboBoxDataBits->setVisible(false);
            ui->labelParity->setVisible(false);
            ui->comboBoxParity->setVisible(false);
            ui->labelStopBits->setVisible(false);
            ui->comboBoxStopBits->setVisible(false);
            ui->checkBoxFlowCtrl->setVisible(false);
            ui->checkBoxXEnable->setVisible(false);
            ui->labelUsername->setVisible(false);
            ui->lineEditUsername->setVisible(false);
            ui->labelPassword->setVisible(false);
            lineEditPassword->setVisible(false);
            ui->lineEditHostname->setText("");
            ui->lineEditHostname->setPlaceholderText(tr("e.g. 127.0.0.1"));
            ui->spinBoxPort->setMinimum(0);
            ui->spinBoxPort->setMaximum(65535);
            ui->spinBoxPort->setValue(23);
            ui->comboBoxWebSocket->setCurrentIndex(0);
            break;
        }
        case Serial: {
            ui->labelHostname->setText(tr("Port Name"));
            ui->labelPort->setText(tr("Baud Rate"));
            ui->comboBoxHostname->setVisible(true);
            ui->pushButtonRefresh->setVisible(true);
            ui->lineEditHostname->setVisible(false);
            ui->labelUsername->setVisible(false);
            ui->lineEditUsername->setVisible(false);
            ui->labelPassword->setVisible(false);
            lineEditPassword->setVisible(false);
            ui->labelPort->setVisible(true);
            ui->spinBoxPort->setVisible(true);
            ui->spinBoxPort->setToolTip(tr("e.g. 110, 300, 600, 1200, 2400, \n4800, 9600, 14400, 19200, 38400, \n56000, 57600, 115200, 128000, 256000, \n460800, 921600"));
            ui->comboBoxRawMode->setVisible(false);
            ui->labelWebSocket->setVisible(false);
            ui->comboBoxWebSocket->setVisible(false);
            ui->labelDataBits->setVisible(true);
            ui->comboBoxDataBits->setVisible(true);
            ui->labelParity->setVisible(true);
            ui->comboBoxParity->setVisible(true);
            ui->labelStopBits->setVisible(true);
            ui->comboBoxStopBits->setVisible(true);
            ui->checkBoxFlowCtrl->setVisible(true);
            ui->checkBoxXEnable->setVisible(true);
            ui->comboBoxDataBits->setCurrentIndex(3);
            ui->comboBoxParity->setCurrentIndex(0);
            ui->comboBoxStopBits->setCurrentIndex(0);
            ui->checkBoxFlowCtrl->setChecked(false);
            ui->checkBoxXEnable->setChecked(false);
            ui->comboBoxHostname->clear();
            QSerialPortInfo serialPortInfo;
            foreach(serialPortInfo, QSerialPortInfo::availablePorts()) {
                if(serialPortInfo.description().isEmpty()) {
                    ui->comboBoxHostname->addItem(serialPortInfo.portName());
                } else {
                    ui->comboBoxHostname->addItem(serialPortInfo.portName()+" - "+serialPortInfo.description());
                }
            }
            ui->comboBoxHostname->setCurrentIndex(0);
            ui->spinBoxPort->setMinimum(0);
            ui->spinBoxPort->setMaximum(INT_MAX);
            ui->spinBoxPort->setValue(115200);
            break;
        }
        case LocalShell: {
            ui->labelHostname->setText(tr("Command"));
            ui->comboBoxHostname->setVisible(false);
            ui->pushButtonRefresh->setVisible(false);
            ui->lineEditHostname->setVisible(true);
            ui->labelUsername->setVisible(false);
            ui->lineEditUsername->setVisible(false);
            ui->labelPassword->setVisible(false);
            lineEditPassword->setVisible(false);
            ui->labelPort->setVisible(false);
            ui->spinBoxPort->setVisible(false);
            ui->spinBoxPort->setToolTip("");
            ui->labelWebSocket->setVisible(false);
            ui->comboBoxRawMode->setVisible(false);
            ui->comboBoxWebSocket->setVisible(false);
            ui->labelDataBits->setVisible(false);
            ui->comboBoxDataBits->setVisible(false);
            ui->labelParity->setVisible(false);
            ui->comboBoxParity->setVisible(false);
            ui->labelStopBits->setVisible(false);
            ui->comboBoxStopBits->setVisible(false);
            ui->checkBoxFlowCtrl->setVisible(false);
            ui->checkBoxXEnable->setVisible(false);
            ui->lineEditHostname->setText("");
            ui->lineEditHostname->setPlaceholderText(tr("e.g. /bin/bash"));
            break;
        }
        case Raw: {
            ui->labelHostname->setText(tr("Hostname"));
            ui->labelPort->setText(tr("Port"));
            ui->labelWebSocket->setText(tr("Mode"));
            ui->comboBoxHostname->setVisible(false);
            ui->pushButtonRefresh->setVisible(false);
            ui->lineEditHostname->setVisible(true);
            ui->labelUsername->setVisible(false);
            ui->lineEditUsername->setVisible(false);
            ui->labelPassword->setVisible(false);
            lineEditPassword->setVisible(false);
            ui->labelPort->setVisible(true);
            ui->spinBoxPort->setVisible(true);
            ui->spinBoxPort->setToolTip("");
            ui->labelWebSocket->setVisible(true);
            ui->comboBoxRawMode->setVisible(true);
            ui->comboBoxWebSocket->setVisible(false);
            ui->labelDataBits->setVisible(false);
            ui->comboBoxDataBits->setVisible(false);
            ui->labelParity->setVisible(false);
            ui->comboBoxParity->setVisible(false);
            ui->labelStopBits->setVisible(false);
            ui->comboBoxStopBits->setVisible(false);
            ui->checkBoxFlowCtrl->setVisible(false);
            ui->checkBoxXEnable->setVisible(false);
            ui->lineEditHostname->setText("");
            ui->lineEditHostname->setPlaceholderText(tr("e.g. 127.0.0.1"));
            ui->spinBoxPort->setMinimum(0);
            ui->spinBoxPort->setMaximum(65535);
            ui->spinBoxPort->setValue(8080);
            ui->comboBoxRawMode->setCurrentIndex(0);
            break;
        }
        case NamePipe:{
            ui->labelHostname->setText(tr("Pipe Name"));
            ui->comboBoxHostname->setVisible(false);
            ui->pushButtonRefresh->setVisible(false);
            ui->lineEditHostname->setVisible(true);
            ui->labelUsername->setVisible(false);
            ui->lineEditUsername->setVisible(false);
            ui->labelPassword->setVisible(false);
            lineEditPassword->setVisible(false);
            ui->labelPort->setVisible(false);
            ui->spinBoxPort->setVisible(false);
            ui->spinBoxPort->setToolTip("");
            ui->comboBoxRawMode->setVisible(false);
            ui->labelWebSocket->setVisible(false);
            ui->comboBoxWebSocket->setVisible(false);
            ui->labelDataBits->setVisible(false);
            ui->comboBoxDataBits->setVisible(false);
            ui->labelParity->setVisible(false);
            ui->comboBoxParity->setVisible(false);
            ui->labelStopBits->setVisible(false);
            ui->comboBoxStopBits->setVisible(false);
            ui->checkBoxFlowCtrl->setVisible(false);
            ui->checkBoxXEnable->setVisible(false);
            ui->lineEditHostname->setText("");
        #if defined(Q_OS_WIN)
            ui->lineEditHostname->setPlaceholderText(tr("e.g. \\\\\\.\\pipe\\namedpipe"));
        #else 
            ui->lineEditHostname->setPlaceholderText(tr("e.g. /tmp/socket"));
        #endif
            break;
        }
        case SSH2: {
            ui->labelHostname->setText(tr("Hostname"));
            ui->labelPort->setText(tr("Port"));
            ui->comboBoxHostname->setVisible(false);
            ui->pushButtonRefresh->setVisible(false);
            ui->lineEditHostname->setVisible(true);
            ui->labelUsername->setVisible(true);
            ui->lineEditUsername->setVisible(true);
            ui->labelPort->setVisible(true);
            ui->spinBoxPort->setVisible(true);
            ui->spinBoxPort->setToolTip("");
            ui->labelWebSocket->setVisible(false);
            ui->comboBoxRawMode->setVisible(false);
            ui->comboBoxWebSocket->setVisible(false);
            ui->labelDataBits->setVisible(false);
            ui->comboBoxDataBits->setVisible(false);
            ui->labelParity->setVisible(false);
            ui->comboBoxParity->setVisible(false);
            ui->labelStopBits->setVisible(false);
            ui->comboBoxStopBits->setVisible(false);
            ui->checkBoxFlowCtrl->setVisible(false);
            ui->checkBoxXEnable->setVisible(false);
            ui->lineEditHostname->setText("");
            ui->lineEditHostname->setPlaceholderText(tr("e.g. 127.0.0.1"));
            ui->spinBoxPort->setMinimum(0);
            ui->spinBoxPort->setMaximum(65535);
            ui->spinBoxPort->setValue(22);
            updateSshAuthFields();
            break;
        }
        case VNC: {
            ui->labelHostname->setText(tr("Hostname"));
            ui->labelPort->setText(tr("Port"));
            ui->comboBoxHostname->setVisible(false);
            ui->pushButtonRefresh->setVisible(false);
            ui->lineEditHostname->setVisible(true);
            ui->labelPassword->setVisible(true);
            lineEditPassword->setVisible(true);
            ui->labelPort->setVisible(true);
            ui->spinBoxPort->setVisible(true);
            ui->spinBoxPort->setToolTip("");
            ui->labelWebSocket->setVisible(false);
            ui->labelUsername->setVisible(false);
            ui->lineEditUsername->setVisible(false);
            ui->comboBoxRawMode->setVisible(false);
            ui->comboBoxWebSocket->setVisible(false);
            ui->labelDataBits->setVisible(false);
            ui->comboBoxDataBits->setVisible(false);
            ui->labelParity->setVisible(false);
            ui->comboBoxParity->setVisible(false);
            ui->labelStopBits->setVisible(false);
            ui->comboBoxStopBits->setVisible(false);
            ui->checkBoxFlowCtrl->setVisible(false);
            ui->checkBoxXEnable->setVisible(false);
            ui->lineEditHostname->setText("");
            ui->lineEditHostname->setPlaceholderText(tr("e.g. 127.0.0.1"));
            ui->spinBoxPort->setMinimum(0);
            ui->spinBoxPort->setMaximum(65535);
            ui->spinBoxPort->setValue(5900);
            break;
        }
        default:
            break;
    }
    adjustSize();
}

void QuickConnectWindow::buttonBoxAccepted(void)
{
    accept();
}

void QuickConnectWindow::accept()
{
    QuickConnectData data;
    data.type = (QuickConnectType)ui->comboBoxProtocol->currentIndex();
    data.saveSession = ui->checkBoxSaveSession->isChecked();
    data.openInTab = ui->checkBoxOpenInTab->isChecked();
    switch(ui->comboBoxProtocol->currentIndex()) {
        case Telnet:
            data.TelnetData.hostname = ui->lineEditHostname->text();
            data.TelnetData.port = ui->spinBoxPort->value();
            data.TelnetData.webSocket = ui->comboBoxWebSocket->currentIndex();
            emit this->sendQuickConnectData(data);
            break;
        case Serial:
            data.SerialData.portName = ui->comboBoxHostname->currentText().split(" - ")[0];
            data.SerialData.baudRate = ui->spinBoxPort->value();
            data.SerialData.dataBits = ui->comboBoxDataBits->currentText().toInt();
            data.SerialData.parity = ui->comboBoxParity->currentIndex();
            data.SerialData.stopBits = ui->comboBoxStopBits->currentText().toInt();
            data.SerialData.flowControl = ui->checkBoxFlowCtrl->isChecked();
            data.SerialData.xEnable = ui->checkBoxXEnable->isChecked();
            emit this->sendQuickConnectData(data);
            break;
        case LocalShell:
            data.LocalShellData.command = ui->lineEditHostname->text();
            emit this->sendQuickConnectData(data);
            break;
        case Raw:
            data.RawData.hostname = ui->lineEditHostname->text();
            data.RawData.port = ui->spinBoxPort->value();
            data.RawData.mode = ui->comboBoxRawMode->currentIndex();
            emit this->sendQuickConnectData(data);
            break;
        case NamePipe:
            data.NamePipeData.pipeName = ui->lineEditHostname->text();
            emit this->sendQuickConnectData(data);
            break;
        case SSH2:
            if(ui->lineEditUsername->text().isEmpty()) {
                QMessageBox::warning(this, tr("Warning"), tr("Username can not be empty!"), QMessageBox::Ok);
                return;
            }
            data.SSH2Data.authType = ui->comboBoxAuthMethod->currentIndex();
            if(data.SSH2Data.authType == SshAuthPassword && lineEditPassword->text().isEmpty()) {
                QMessageBox::warning(this, tr("Warning"), tr("Password can not be empty!"), QMessageBox::Ok);
                return;
            }
            if(data.SSH2Data.authType == SshAuthPublicKey && ui->lineEditPrivateKey->text().isEmpty()) {
                QMessageBox::warning(this, tr("SSH2 Error"), tr("Private key is required for public key authentication."));
                return;
            }
            data.SSH2Data.hostname = ui->lineEditHostname->text();
            data.SSH2Data.port = ui->spinBoxPort->value();
            data.SSH2Data.username = ui->lineEditUsername->text();
            if(data.SSH2Data.authType == SshAuthPassword) {
                data.SSH2Data.password = lineEditPassword->text();
                data.SSH2Data.publicKey.clear();
                data.SSH2Data.privateKey.clear();
                data.SSH2Data.passphrase.clear();
            } else {
                data.SSH2Data.password.clear();
                data.SSH2Data.privateKey = ui->lineEditPrivateKey->text();
                data.SSH2Data.publicKey = ui->lineEditPublicKey->text();
                data.SSH2Data.passphrase = lineEditPassphrase->text();
            }
            emit this->sendQuickConnectData(data);
            break;
        case VNC:
            if(lineEditPassword->text().isEmpty()) {
                QMessageBox::warning(this, tr("Warning"), tr("Password can not be empty!"), QMessageBox::Ok);
                return;
            }
            data.VNCData.hostname = ui->lineEditHostname->text();
            data.VNCData.port = ui->spinBoxPort->value();
            data.VNCData.password = lineEditPassword->text();
            emit this->sendQuickConnectData(data);
            break;
        default:
            break;
    }

    QDialog::accept();
}

void QuickConnectWindow::buttonBoxRejected(void)
{
    emit this->rejected();
}

void QuickConnectWindow::showEvent(QShowEvent *event)
{
    ui->retranslateUi(this);
    QDialog::showEvent(event);
}

void QuickConnectWindow::reset(void)
{
    comboBoxProtocolChanged(ui->comboBoxProtocol->currentIndex());
}

void QuickConnectWindow::setQuickConnectData(QuickConnectData data) 
{
    ui->comboBoxProtocol->setCurrentIndex((int)data.type);
    comboBoxProtocolChanged((int)data.type);
    switch(data.type) {
        case Telnet:
            ui->lineEditHostname->setText(data.TelnetData.hostname);
            ui->spinBoxPort->setValue(data.TelnetData.port);
            ui->comboBoxWebSocket->setCurrentIndex(data.TelnetData.webSocket);
            break;
        case Serial:
            ui->comboBoxHostname->setCurrentText(data.SerialData.portName);
            ui->spinBoxPort->setValue(data.SerialData.baudRate);
            ui->comboBoxDataBits->setCurrentText(QString::number(data.SerialData.dataBits));
            ui->comboBoxParity->setCurrentIndex(data.SerialData.parity);
            ui->comboBoxStopBits->setCurrentText(QString::number(data.SerialData.stopBits));
            ui->checkBoxFlowCtrl->setChecked(data.SerialData.flowControl);
            ui->checkBoxXEnable->setChecked(data.SerialData.xEnable);
            break;
        case LocalShell:
            ui->lineEditHostname->setText(data.LocalShellData.command);
            break;
        case Raw:
            ui->lineEditHostname->setText(data.RawData.hostname);
            ui->spinBoxPort->setValue(data.RawData.port);
            ui->comboBoxRawMode->setCurrentIndex(data.RawData.mode);
            break;
        case NamePipe:
            ui->lineEditHostname->setText(data.NamePipeData.pipeName);
            break;
        case SSH2:
            ui->lineEditHostname->setText(data.SSH2Data.hostname);
            ui->spinBoxPort->setValue(data.SSH2Data.port);
            ui->lineEditUsername->setText(data.SSH2Data.username);
            ui->comboBoxAuthMethod->setCurrentIndex(data.SSH2Data.authType);
            ui->lineEditPrivateKey->setText(data.SSH2Data.privateKey);
            ui->lineEditPublicKey->setText(data.SSH2Data.publicKey);
            lineEditPassphrase->setText(data.SSH2Data.passphrase);
            lineEditPassphrase->setPasswordShown(false);
            if(data.SSH2Data.authType == SshAuthPassword) {
                lineEditPassword->setText(data.SSH2Data.password);
            } else {
                lineEditPassword->clear();
            }
            updateSshAuthFields();
            break;
        case VNC:
            ui->lineEditHostname->setText(data.VNCData.hostname);
            ui->spinBoxPort->setValue(data.VNCData.port);
            lineEditPassword->setText(data.VNCData.password);
            break;
        default:
            break;
    }
}

void QuickConnectWindow::retranslateUi()
{
    setWindowTitle(tr("Quick Connect"));
    ui->retranslateUi(this);
}
