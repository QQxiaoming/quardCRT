/*
 * This file is part of the https://github.com/QQxiaoming/quardCRT.git
 * project.
 *
 * Copyright (C) 2024 Quard <qiaoqm@aliyun.com>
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
#ifndef SCRIPTBRIDGE_H
#define SCRIPTBRIDGE_H

#include <QString>
#include <QStringList>

class CentralWidget;

class ScriptBridge
{
public:
    explicit ScriptBridge(CentralWidget *centralWidget);

    QString activePrinter() const;
    void setActivePrinter(const QString &name);
    QString scriptFullName() const;
    int activeTabId() const;
    int activeSessionId() const;

    void messageNotifications(const QString &message);
    void messageBox(const QString &message, const QString &title, int buttons);
    QString prompt(const QString &prompt, const QString &name, const QString &input, bool password);
    QString fileOpenDialog(const QString &title, const QString &buttonLabel,
                           const QString &directory, const QString &filter);
    QString fileSaveDialog(const QString &title, const QString &buttonLabel,
                           const QString &directory, const QString &filter);
    void windowActivate();
    void windowShow(int type);
    int windowShowType() const;
    bool windowActive() const;
    QString commandWindowText() const;
    void setCommandWindowText(const QString &text);
    void commandWindowSend();
    bool commandWindowVisible() const;
    void setCommandWindowVisible(bool enable);

    QString downloadFolder() const;
    void addToUploadList(const QString &file);
    void clearUploadList();
    int receiveKermit();
    int sendKermit(const QString &file);
    int receiveXmodem(const QString &file);
    int sendXmodem(const QString &file);
    int receiveYmodem();
    int sendYmodem(const QString &file);
    int sendZmodem();

    int screenSend(const QString &text, bool synchronous, int id);
    int screenInstallWaitString(const QStringList &strings, int timeout,
                                bool caseInsensitive, int mode, int id);
    int screenGetCurrentRow(int id) const;
    int screenGetCurrentColumn(int id) const;
    int screenGetRows(int id) const;
    int screenGetColumns(int id) const;
    QString screenGetSelection(int id) const;
    void screenClear(int id);
    QString screenGet(int row1, int col1, int row2, int col2, int id) const;
    QString screenGet2(int row1, int col1, int row2, int col2, int id) const;
    void screenPrint(int id);
    void screenShortcut(const QString &path, int id);
    void screenSendKeys(const QStringList &keys, int id);

    bool sessionGetLocked(int id) const;
    bool sessionGetConnected(int id) const;
    bool sessionGetLogging(int id) const;
    int sessionLock(const QString &password, int lockAllSessions, int id);
    int sessionUnlock(const QString &password, int lockAllSessions, int id);
    int sessionConnect(const QString &command, int id);
    void sessionDisconnect(int id);
    void sessionLog(int enable, int id);

    int tabGetNumber(int id) const;
    int tabCheckScreenId(int tabId, int screenId) const;
    void tabActivate(int tabId, int screenId);

    int runSpecialCommand(const QString &command);
    QString specialCommandResult() const;

private:
    CentralWidget *m_centralWidget;
    QString m_specialCommandResult;
};

#endif // SCRIPTBRIDGE_H
