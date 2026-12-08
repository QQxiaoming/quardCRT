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
#include "pycore.h"
#include "misc.h"

#include <QString>
#include <QStringList>
#include <QFile>
#include <QTextStream>
#include <QDebug>

#include "mainwindow.h"
#include "pyrun.h"

PyRun::PyRun(QObject *parent)
    : QThread{parent},
      scriptBridge(static_cast<CentralWidget *>(parent)) {
    QString pythonHome;
    if(PyRun::overridePythonLibPath.isEmpty()) {
    #if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        pythonHome = Misc::applicationDirPath() + "/pythonlib";
    #elif defined(Q_OS_MACOS)
        pythonHome = Misc::applicationDirPath() + "/../Frameworks/pythonlib";
    #endif
    } else {
        pythonHome = PyRun::overridePythonLibPath;
    }
    if (QDir(pythonHome).exists()) {
        std::wstring  pythonHomeWStr = pythonHome.toStdWString();
        const wchar_t* pythonHomeStr = pythonHomeWStr.c_str();
        Py_SetPythonHome(pythonHomeStr);
    } else {
        qDebug() << "Python home not overriden, Maybe in debug mode, using system python";
    }
    Py_Initialize();

    PyObject* quardCRTModule = PyCore::PyInit_quardCRT(this);
    if (quardCRTModule == nullptr) {
        qDebug() << "Failed to import quadCRT module";
    }
    PyObject* sysModules = PyImport_GetModuleDict();
    PyDict_SetItemString(sysModules, "quardCRT", quardCRTModule);

    const char * version = Py_GetVersion();
    pyVersion = QString::fromUtf8(version);
    const char * platform = Py_GetPlatform();
    pyVersion.append("\n\nPlatform: " + QString::fromUtf8(platform));
    const char * copyright = Py_GetCopyright();
    pyVersion.append("\n\n" + QString::fromUtf8(copyright));

    mainPythonThreadState = PyEval_SaveThread();
    start();
}

PyRun::~PyRun() {
    m_exit = true;
    for(int i=0;i<30;i++) {
        if(isRunning()) {
            cancelScript();
        }
        condition.wakeOne();
        if(wait(100)){
            break;
        }
    }
    condition.wakeOne();
    wait();
    PyEval_RestoreThread(mainPythonThreadState);
    mainPythonThreadState = nullptr;
    Py_Finalize();
}

void PyRun::cancelScript(void) {
    QMutexLocker locker(&mutexUserStop);
    m_userStop = true;
    emitWaitForStringFinished("",-1);
}

bool PyRun::isStopScript(void) { 
    QMutexLocker locker(&mutexUserStop);
    if(m_userStop){
        if(!m_exit)
            m_userStop = false;
        return true;
    }
    return false;
}

void PyRun::runScript(struct ScriptInfo *scriptInfo) {
    QMutexLocker locker(&mutex);
    runScriptList.enqueue(*scriptInfo);
    condition.wakeOne();
}

void PyRun::runScriptFile(const QString &scriptFile, QString *result, int *ret) {
    if(result != nullptr) {
        volatile bool finished = false;
        struct ScriptInfo scriptInfo = {0,scriptFile,result,ret,&finished};
        runScript(&scriptInfo);
        while(!finished) {
            qApp->processEvents();
        }
    } else {
        struct ScriptInfo scriptInfo = {0,scriptFile,nullptr,nullptr,nullptr};
        runScript(&scriptInfo);
    }
}

void PyRun::runScriptStr(const QString &scriptStr, QString *result, int *ret) {
    if(result != nullptr) {
        volatile bool finished = false;
        struct ScriptInfo scriptInfo = {1,scriptStr,result,ret,&finished};
        runScript(&scriptInfo);
        while(!finished) {
            qApp->processEvents();
        }
    } else {
        struct ScriptInfo scriptInfo = {1,scriptStr,nullptr,nullptr,nullptr};
        runScript(&scriptInfo);
    }
}

void PyRun::run() {
    while(m_exit == false) {
        mutex.lock();
        while(runScriptList.isEmpty()) {
            condition.wait(&mutex);
            if(m_exit) {
                mutex.unlock();
                return;
            }
        }
        //QStringList script = runScriptList.dequeue();
        struct ScriptInfo scriptInfo = runScriptList.dequeue();
        mutex.unlock();
        m_running = true;
        emit runScriptStarted();
        const PyGILState_STATE gilState = PyGILState_Ensure();
        PyEval_SetProfile(reinterpret_cast<Py_tracefunc>(PyCore::stop_script), nullptr);
        QString *result = scriptInfo.result;
        if(scriptInfo.type == 0) {
            if(result != nullptr)
                *result = runScriptFileInternal(scriptInfo.script, scriptInfo.ret);
            else
                runScriptFileInternal(scriptInfo.script,nullptr);
        } else if(scriptInfo.type == 1) {
            if(result != nullptr)
                *result = runScriptStrInternal(scriptInfo.script, scriptInfo.ret);
            else
                runScriptStrInternal(scriptInfo.script,nullptr);
        }
        PyEval_SetProfile(nullptr, nullptr);
        PyGILState_Release(gilState);
        if(scriptInfo.finished != nullptr)
            *scriptInfo.finished = true;
        m_running = false;
        emit runScriptFinished();
    }
}

QString PyRun::runScriptFileInternal(const QString &scriptFile, int *sret) {
    QFile file(scriptFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug() << "Failed to open script file";
        return QString();
    }
    QTextStream in(&file);
    QStringList lines;
    while (!in.atEnd()) {
        QString line = in.readLine();
        lines.append(line);
    }
    file.close();
    QString script = lines.join("\n");
    QByteArray scriptBytes = script.toUtf8();
    const char* scriptStr = scriptBytes.constData();

    PyObject* ioModule = PyImport_ImportModule("io");
    PyObject* stringIO = PyObject_CallMethod(ioModule, "StringIO", nullptr);
    PyObject* sysModule = PyImport_ImportModule("sys");
    PyObject_SetAttrString(sysModule, "stdout", stringIO);

    int ret = PyRun_SimpleString(scriptStr);
    if(sret) {
        *sret = ret;
    }

    PyObject* output = PyObject_CallMethod(stringIO, "getvalue", nullptr);
    const char* outputStr = PyUnicode_AsUTF8(output);
    QString outputQString = QString::fromUtf8(outputStr);
    Py_DECREF(output);
    Py_DECREF(ioModule);
    Py_DECREF(stringIO);
    Py_DECREF(sysModule);

    if(!sret) {
        messageNotifications(tr("Script finished with return code: ") + QString::number(ret));
    }

    return outputQString;
}

QString PyRun::runScriptStrInternal(const QString &scriptStr, int *sret) {
    QByteArray scriptBytes = scriptStr.toUtf8();
    const char* scriptString = scriptBytes.constData();

    PyObject* ioModule = PyImport_ImportModule("io");
    PyObject* stringIO = PyObject_CallMethod(ioModule, "StringIO", nullptr);
    PyObject* sysModule = PyImport_ImportModule("sys");
    PyObject_SetAttrString(sysModule, "stdout", stringIO);

    int ret = PyRun_SimpleString(scriptString);
    if(sret) {
        *sret = ret;
    }

    PyObject* output = PyObject_CallMethod(stringIO, "getvalue", nullptr);
    const char* outputStr = PyUnicode_AsUTF8(output);
    QString outputQString = QString::fromUtf8(outputStr);
    Py_DECREF(output);
    Py_DECREF(ioModule);
    Py_DECREF(stringIO);
    Py_DECREF(sysModule);

    if(!sret) {
        messageNotifications(tr("Script finished with return code: ") + QString::number(ret));
    }
    
    return outputQString;
}

QString PyRun::getActivePrinter(void) {
    return scriptBridge.activePrinter();
}

void PyRun::setActivePrinter(const QString &name) {
    scriptBridge.setActivePrinter(name);
}

QString PyRun::getScriptFullName(void) {
    return scriptBridge.scriptFullName();
}

QString PyRun::getVersion(void) {
    return VERSION;
}

int PyRun::getActiveTabId(void) {
    return scriptBridge.activeTabId();
}

int PyRun::getActiveSessionId(void) {
    return scriptBridge.activeSessionId();
}

void PyRun::messageBox(const QString &messageStr, const QString &titleStr, int buttons) {
    scriptBridge.messageBox(messageStr, titleStr, buttons);
}

void PyRun::messageNotifications(const QString &messageStr) {
    scriptBridge.messageNotifications(messageStr);
}

QString PyRun::prompt(const QString &promptStr, const QString &nameStr,
                      const QString &inputStr, bool password) {
    return scriptBridge.prompt(promptStr, nameStr, inputStr, password);
}

QString PyRun::fileOpenDialog(const QString &titleStr, const QString &buttonLabelStr,
                              const QString &directoryStr, const QString &filterStr) {
    return scriptBridge.fileOpenDialog(titleStr, buttonLabelStr, directoryStr, filterStr);
}

QString PyRun::fileSaveDialog(const QString &titleStr, const QString &buttonLabelStr,
                              const QString &directoryStr, const QString &filterStr) {
    return scriptBridge.fileSaveDialog(titleStr, buttonLabelStr, directoryStr, filterStr);
}

void PyRun::windowActivate(void) {
    scriptBridge.windowActivate();
}

void PyRun::windowShow(int type) {
    scriptBridge.windowShow(type);
}

int PyRun::getWindowShowType(void) {
    return scriptBridge.windowShowType();
}

bool PyRun::getWindowActive(void) {
    return scriptBridge.windowActive();
}

QStringList PyRun::getArguments(void) {
    return qApp->arguments();
}

QString PyRun::getCommandWindowText(void) {
    return scriptBridge.commandWindowText();
}

void PyRun::setCommandWindowText(const QString &text) {
    scriptBridge.setCommandWindowText(text);
}

void PyRun::commandWindowSend(void) {
    scriptBridge.commandWindowSend();
}

bool PyRun::getCommandWindowVisibled(void) {
    return scriptBridge.commandWindowVisible();
}

void PyRun::setCommandWindowVisibled(bool enable) {
    scriptBridge.setCommandWindowVisible(enable);
}

QString PyRun::getDownloadFolder(void) {
    return scriptBridge.downloadFolder();
}

void PyRun::addToUploadList(const QString &file) {
    scriptBridge.addToUploadList(file);
}

void PyRun::clearUploadList(void) {
    scriptBridge.clearUploadList();
}

int PyRun::receiveKermit(void) {
    return scriptBridge.receiveKermit();
}

int PyRun::sendKermit(const QString &file) {
    return scriptBridge.sendKermit(file);
}

int PyRun::receiveXmodem(const QString &file) {
    return scriptBridge.receiveXmodem(file);
}

int PyRun::sendXmodem(const QString &file) {
    return scriptBridge.sendXmodem(file);
}

int PyRun::receiveYmodem(void) {
    return scriptBridge.receiveYmodem();
}

int PyRun::sendYmodem(const QString &file) {
    return scriptBridge.sendYmodem(file);
}

int PyRun::sendZmodem(void) {
    return scriptBridge.sendZmodem();
}

int PyRun::screenSend(const QString &str, bool synchronous, int id) {
    return scriptBridge.screenSend(str, synchronous, id);
}

QString PyRun::screenWaitForString(const QStringList &strList, int timeout,
                                   bool bcaseInsensitive, int &matchIndex, int id) {
    scriptBridge.screenInstallWaitString(strList, timeout, bcaseInsensitive, 0, id);

    QMutexLocker locker(&waitForStringMutex);
    waitForStringCondition.wait(&waitForStringMutex);
    if (m_userStop) {
        matchIndex = -1;
        return QString();
    }
    matchIndex = waitForStringMatchIndex;
    return waitForStringStrResult;
}

QString PyRun::screenReadString(const QStringList &strList, int timeout,
                                bool bcaseInsensitive, int &matchIndex, int id) {
    scriptBridge.screenInstallWaitString(strList, timeout, bcaseInsensitive, 1, id);

    QMutexLocker locker(&waitForStringMutex);
    waitForStringCondition.wait(&waitForStringMutex);
    if (m_userStop) {
        matchIndex = -1;
        return QString();
    }
    matchIndex = waitForStringMatchIndex;
    return waitForStringStrResult;
}

int PyRun::screenGetCurrentRow(int id) {
    return scriptBridge.screenGetCurrentRow(id);
}

int PyRun::screenGetCurrentColumn(int id) {
    return scriptBridge.screenGetCurrentColumn(id);
}

int PyRun::screenGetRows(int id) {
    return scriptBridge.screenGetRows(id);
}

int PyRun::screenGetColumns(int id) {
    return scriptBridge.screenGetColumns(id);
}

QString PyRun::screenGetSelection(int id) {
    return scriptBridge.screenGetSelection(id);
}

void PyRun::screenClear(int id) {
    scriptBridge.screenClear(id);
}

QString PyRun::screenGet(int row1, int col1, int row2, int col2, int id) {
    return scriptBridge.screenGet(row1, col1, row2, col2, id);
}

QString PyRun::screenGet2(int row1, int col1, int row2, int col2, int id) {
    return scriptBridge.screenGet2(row1, col1, row2, col2, id);
}

void PyRun::screenPrint(int id) {
    scriptBridge.screenPrint(id);
}

void PyRun::screenShortcut(const QString &path, int id) {
    scriptBridge.screenShortcut(path, id);
}

void PyRun::screenSendKeys(const QStringList &keys, int id) {
    scriptBridge.screenSendKeys(keys, id);
}

int PyRun::sessionLock(const QString &prompt, const QString &password,
                       int lockallsessions, int id) {
    Q_UNUSED(prompt);
    return scriptBridge.sessionLock(password, lockallsessions, id);
}

int PyRun::sessionUnlock(const QString &prompt, const QString &password,
                         int lockallsessions, int id) {
    Q_UNUSED(prompt);
    return scriptBridge.sessionUnlock(password, lockallsessions, id);
}

int PyRun::sessionConnect(const QString &cmd, int id) {
    return scriptBridge.sessionConnect(cmd, id);
}

void PyRun::sessionDisconnect(int id) {
    scriptBridge.sessionDisconnect(id);
}

void PyRun::sessionLog(int enable, int id) {
    scriptBridge.sessionLog(enable, id);
}

bool PyRun::sessionGetLocked(int id) {
    return scriptBridge.sessionGetLocked(id);
}

bool PyRun::sessionGetConnected(int id) {
    return scriptBridge.sessionGetConnected(id);
}

bool PyRun::sessionGetLogging(int id) {
    return scriptBridge.sessionGetLogging(id);
}

int PyRun::tabGetnumber(int id) {
    return scriptBridge.tabGetNumber(id);
}

int PyRun::tabCheckScreenId(int tabId, int screenId) {
    return scriptBridge.tabCheckScreenId(tabId, screenId);
}

void PyRun::tabActivate(int tabId, int screenId) {
    scriptBridge.tabActivate(tabId, screenId);
}

int PyRun::runSpecialCmd(const QString &cmd, const QStringList &arg) {
    Q_UNUSED(arg);
    return scriptBridge.runSpecialCommand(cmd);
}

QString PyRun::getSpecialCmdResult(void) {
    return scriptBridge.specialCommandResult();
}

QString PyRun::overridePythonLibPath = QString();
void PyRun::setOverridePythonLib(const QString &path) {
    PyRun::overridePythonLibPath = path;
}
