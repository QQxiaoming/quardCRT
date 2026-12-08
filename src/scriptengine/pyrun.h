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
#ifndef PYRUN_H
#define PYRUN_H

#include <QThread>
#include <QString>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>
#include <QDebug>

#include "scriptbridge.h"

struct _ts;

class PyRun : public QThread
{
    Q_OBJECT
public:
    explicit PyRun(QObject *parent = nullptr);
    ~PyRun();

    QString getPyVersion(void) { return pyVersion; }
    void runScriptFile(const QString &scriptFile, QString *result = nullptr, int *ret = nullptr);
    void runScriptStr(const QString &scriptStr, QString *result = nullptr, int *ret = nullptr);
    bool isRunning(void) { return m_running; }
    void cancelScript(void);
    bool isStopScript(void);
    void emitWaitForStringFinished(const QString &str, int matchIndex) {
        QMutexLocker locker(&waitForStringMutex);
        waitForStringStrResult = str;
        waitForStringMatchIndex = matchIndex;
        waitForStringCondition.wakeOne();
        Q_UNUSED(str);
    }

    QString getActivePrinter(void);
    void setActivePrinter(const QString &name);
    QString getScriptFullName(void);
    QString getVersion(void);
    int runSpecialCmd(const QString &cmd, const QStringList &arg);
    QString getSpecialCmdResult(void);
    int getActiveTabId(void);
    int getActiveSessionId(void);
    void messageNotifications(const QString &messageStr);
    void messageBox(const QString &messageStr, const QString &titleStr, int buttons);
    QString prompt(const QString &promptStr, const QString &nameStr, const QString &inputStr, bool password);
    QString fileOpenDialog(const QString &titleStr, const QString &buttonLabelStr, const QString &directoryStr, const QString &filterStr);
    QString fileSaveDialog(const QString &titleStr, const QString &buttonLabelStr, const QString &directoryStr, const QString &filterStr);
    void windowActivate(void);
    void windowShow(int type);
    int getWindowShowType(void);
    bool getWindowActive(void);
    QStringList getArguments(void);
    QString getCommandWindowText(void);
    void setCommandWindowText(const QString &text);
    void commandWindowSend(void);
    QString getDownloadFolder(void);
    bool getCommandWindowVisibled(void);
    void setCommandWindowVisibled(bool enable);
    void addToUploadList(const QString &file);
    void clearUploadList(void);
    int receiveKermit(void);
    int sendKermit(const QString &file);
    int receiveXmodem(const QString &file);
    int sendXmodem(const QString &file);
    int receiveYmodem(void);
    int sendYmodem(const QString &file);
    int sendZmodem(void);

    int screenSend(const QString &str, bool synchronous, int id = -1);
    QString screenWaitForString(const QStringList &strList, int timeout, bool bcaseInsensitive, int &matchIndex, int id = -1);
    QString screenReadString(const QStringList &strList, int timeout, bool bcaseInsensitive, int &matchIndex, int id = -1);
    int screenGetCurrentRow(int id = -1);
    int screenGetCurrentColumn(int id = -1);
    int screenGetRows(int id = -1);
    int screenGetColumns(int id = -1);
    QString screenGetSelection(int id = -1);
    void screenClear(int id = -1);
    QString screenGet(int row1, int col1, int row2, int col2, int id = -1);
    QString screenGet2(int row1, int col1, int row2, int col2, int id = -1);
    void screenPrint(int id = -1);
    void screenShortcut(const QString &path, int id = -1);
    void screenSendKeys(const QStringList &keys, int id = -1);

    bool sessionGetLocked(int id = -1);
    bool sessionGetConnected(int id = -1);
    bool sessionGetLogging(int id = -1);
    int sessionLock(const QString &prompt, const QString &password, int lockallsessions, int id = -1);
    int sessionUnlock(const QString &prompt, const QString &password, int lockallsessions, int id = -1);
    int sessionConnect(const QString &cmd, int id = -1);
    void sessionDisconnect(int id = -1);
    void sessionLog(int enable, int id = -1);

    int tabGetnumber(int id);
    int tabCheckScreenId(int tabId, int screenId);
    void tabActivate(int tabId, int screenId);

    static void setOverridePythonLib(const QString &path);

signals:
    void runScriptStarted(void);
    void runScriptFinished(void);
    void waitForStringFinished(const QString &str);

private:
    struct ScriptInfo {
        int type;
        QString script;
        QString *result;
        int *ret;
        volatile bool *finished;
    };
    void runScript(struct ScriptInfo *scriptInfo);
    QString runScriptFileInternal(const QString &scriptFile, int *sret);
    QString runScriptStrInternal(const QString &scriptStr, int *sret);

protected:
    void run();

private:
    QMutex mutex;
    QQueue<struct ScriptInfo> runScriptList;
    QWaitCondition condition;

    QMutex waitForStringMutex;
    QWaitCondition waitForStringCondition;
    QString waitForStringStrResult;
    int waitForStringMatchIndex;

    bool m_exit = false;
    bool m_running = false;
    QMutex mutexUserStop;
    bool m_userStop = false;

    QString pyVersion;
    static QString overridePythonLibPath;
    struct _ts *mainPythonThreadState = nullptr;

    ScriptBridge scriptBridge;
};

#endif // PYRUN_H
