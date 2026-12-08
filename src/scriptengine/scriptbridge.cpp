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
#include "scriptbridge.h"

#include "filedialog.h"
#include "mainwindow.h"
#include "scriptkeymap.h"

#include <QBitmap>
#include <QDialog>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QThread>
#include <QVBoxLayout>

#include <optional>
#include <type_traits>
#include <utility>

namespace {

template <typename Func>
auto invokeOnUiThread(CentralWidget *centralWidget, Func &&func)
    -> std::invoke_result_t<Func &>
{
    using Result = std::invoke_result_t<Func &>;

    if (QThread::currentThread() == centralWidget->thread()) {
        return func();
    }

    if constexpr (std::is_void_v<Result>) {
        const bool invoked = QMetaObject::invokeMethod(
            centralWidget, [&func] { func(); }, Qt::BlockingQueuedConnection);
        if (!invoked) {
            qFatal("Failed to invoke script bridge operation on the UI thread");
        }
    } else {
        std::optional<Result> result;
        const bool invoked = QMetaObject::invokeMethod(
            centralWidget, [&func, &result] { result.emplace(func()); },
            Qt::BlockingQueuedConnection);
        if (!invoked) {
            qFatal("Failed to invoke script bridge operation on the UI thread");
        }
        return std::move(*result);
    }
}

class SpecialDialog : public QDialog
{
public:
    explicit SpecialDialog(QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setAttribute(Qt::WA_StyledBackground, true);
        setStyleSheet("QWidget#MyDialog {background-color: transparent;}");
#if defined(Q_OS_MACOS) || defined(Q_OS_IOS)
        setWindowFlags(Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::FramelessWindowHint);
#else
        setWindowFlags(Qt::SubWindow | Qt::FramelessWindowHint);
#endif
        QPixmap pix;
        pix.load(":/icons/icons/about2.png", 0,
                 Qt::AvoidDither | Qt::ThresholdDither | Qt::ThresholdAlphaDither);
        resize(pix.size());
        setMask(QBitmap(pix.mask()));
        auto *layout = new QVBoxLayout(this);
        auto *label = new QLabel(
            "<html><head/><body><p align=\"center\">I love Tangtang!</p></body></html>",
            this);
        layout->addWidget(label);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        painter.drawPixmap(0, 0, width(), height(), QPixmap(":/icons/icons/about2.png"));
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            accept();
        }
    }
};

}

ScriptBridge::ScriptBridge(CentralWidget *centralWidget)
    : m_centralWidget(centralWidget)
{
    Q_ASSERT(m_centralWidget);
}

QString ScriptBridge::activePrinter() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getActivePrinter(); });
}

void ScriptBridge::setActivePrinter(const QString &name)
{
    invokeOnUiThread(m_centralWidget, [this, &name] { m_centralWidget->se_setActivePrinter(name); });
}

QString ScriptBridge::scriptFullName() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getScriptFullName(); });
}

int ScriptBridge::activeTabId() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getActiveTabId(); });
}

int ScriptBridge::activeSessionId() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getActiveSessionId(); });
}

void ScriptBridge::messageNotifications(const QString &message)
{
    invokeOnUiThread(m_centralWidget, [this, &message] { m_centralWidget->se_messageNotifications(message); });
}

void ScriptBridge::messageBox(const QString &message, const QString &title, int buttons)
{
    Q_UNUSED(buttons);
    invokeOnUiThread(m_centralWidget, [this, &message, &title] {
        QMessageBox::information(m_centralWidget, title, message);
    });
}

QString ScriptBridge::prompt(const QString &prompt, const QString &name,
                             const QString &input, bool password)
{
    return invokeOnUiThread(m_centralWidget, [this, &prompt, &name, &input, password] {
        const auto mode = password ? QLineEdit::Password : QLineEdit::Normal;
        return QInputDialog::getText(m_centralWidget, prompt, name, mode, input);
    });
}

QString ScriptBridge::fileOpenDialog(const QString &title, const QString &buttonLabel,
                                     const QString &directory, const QString &filter)
{
    Q_UNUSED(buttonLabel);
    return invokeOnUiThread(m_centralWidget, [this, &title, &directory, &filter] {
        return FileDialog::getOpenFileName(m_centralWidget, title, directory, filter);
    });
}

QString ScriptBridge::fileSaveDialog(const QString &title, const QString &buttonLabel,
                                     const QString &directory, const QString &filter)
{
    Q_UNUSED(buttonLabel);
    return invokeOnUiThread(m_centralWidget, [this, &title, &directory, &filter] {
        return FileDialog::getSaveFileName(m_centralWidget, title, directory, filter);
    });
}

void ScriptBridge::windowActivate()
{
    invokeOnUiThread(m_centralWidget, [this] { m_centralWidget->se_activateWindow(); });
}

void ScriptBridge::windowShow(int type)
{
    invokeOnUiThread(m_centralWidget, [this, type] { m_centralWidget->se_windowShow(type); });
}

int ScriptBridge::windowShowType() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getWindowShowType(); });
}

bool ScriptBridge::windowActive() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getWindowActive(); });
}

QString ScriptBridge::commandWindowText() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getCommandWindowText(); });
}

void ScriptBridge::setCommandWindowText(const QString &text)
{
    invokeOnUiThread(m_centralWidget, [this, &text] { m_centralWidget->se_setCommandWindowText(text); });
}

void ScriptBridge::commandWindowSend()
{
    invokeOnUiThread(m_centralWidget, [this] { m_centralWidget->se_commandWindowSend(); });
}

bool ScriptBridge::commandWindowVisible() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getCommandWindowVisibled(); });
}

void ScriptBridge::setCommandWindowVisible(bool enable)
{
    invokeOnUiThread(m_centralWidget, [this, enable] {
        m_centralWidget->se_getCommandWindowVisibled(enable);
    });
}

QString ScriptBridge::downloadFolder() const
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_getDownloadFolder(); });
}

void ScriptBridge::addToUploadList(const QString &file)
{
    invokeOnUiThread(m_centralWidget, [this, &file] { m_centralWidget->se_addToUploadList(file); });
}

void ScriptBridge::clearUploadList()
{
    invokeOnUiThread(m_centralWidget, [this] { m_centralWidget->se_clearUploadList(); });
}

int ScriptBridge::receiveKermit()
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_receiveKermit(); });
}

int ScriptBridge::sendKermit(const QString &file)
{
    return invokeOnUiThread(m_centralWidget, [this, &file] {
        return m_centralWidget->se_sendKermit({file});
    });
}

int ScriptBridge::receiveXmodem(const QString &file)
{
    return invokeOnUiThread(m_centralWidget, [this, &file] {
        return m_centralWidget->se_receiveXmodem(file);
    });
}

int ScriptBridge::sendXmodem(const QString &file)
{
    return invokeOnUiThread(m_centralWidget, [this, &file] {
        return m_centralWidget->se_sendXmodem(file);
    });
}

int ScriptBridge::receiveYmodem()
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_receiveYmodem(); });
}

int ScriptBridge::sendYmodem(const QString &file)
{
    return invokeOnUiThread(m_centralWidget, [this, &file] {
        return m_centralWidget->se_sendYmodem({file});
    });
}

int ScriptBridge::sendZmodem()
{
    return invokeOnUiThread(m_centralWidget, [this] { return m_centralWidget->se_sendZmodem(); });
}

int ScriptBridge::screenSend(const QString &text, bool synchronous, int id)
{
    invokeOnUiThread(m_centralWidget, [this, &text, synchronous, id] {
        m_centralWidget->se_screenSend(text, synchronous, id);
    });
    return 0;
}

int ScriptBridge::screenInstallWaitString(const QStringList &strings, int timeout,
                                          bool caseInsensitive, int mode, int id)
{
    return invokeOnUiThread(m_centralWidget, [this, &strings, timeout, caseInsensitive, mode, id] {
        return m_centralWidget->se_installWaitString(strings, timeout, caseInsensitive, mode, id);
    });
}

int ScriptBridge::screenGetCurrentRow(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_screenGetCurrentRow(id); });
}

int ScriptBridge::screenGetCurrentColumn(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_screenGetCurrentColumn(id); });
}

int ScriptBridge::screenGetRows(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_screenGetRows(id); });
}

int ScriptBridge::screenGetColumns(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_screenGetColumns(id); });
}

QString ScriptBridge::screenGetSelection(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_screenGetSelection(id); });
}

void ScriptBridge::screenClear(int id)
{
    invokeOnUiThread(m_centralWidget, [this, id] { m_centralWidget->se_screenClear(id); });
}

QString ScriptBridge::screenGet(int row1, int col1, int row2, int col2, int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, row1, col1, row2, col2, id] {
        return m_centralWidget->se_screenGet(row1, col1, row2, col2, id);
    });
}

QString ScriptBridge::screenGet2(int row1, int col1, int row2, int col2, int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, row1, col1, row2, col2, id] {
        return m_centralWidget->se_screenGet2(row1, col1, row2, col2, id);
    });
}

void ScriptBridge::screenPrint(int id)
{
    invokeOnUiThread(m_centralWidget, [this, id] { m_centralWidget->se_screenPrint(id); });
}

void ScriptBridge::screenShortcut(const QString &path, int id)
{
    invokeOnUiThread(m_centralWidget, [this, &path, id] {
        m_centralWidget->se_screenShortcut(path, id);
    });
}

void ScriptBridge::screenSendKeys(const QStringList &keys, int id)
{
    const QList<Qt::Key> qtKeys = ScriptKeyMap::fromNames(keys);
    invokeOnUiThread(m_centralWidget, [this, &qtKeys, id] {
        m_centralWidget->se_screenSendKeys(qtKeys, id);
    });
}

bool ScriptBridge::sessionGetLocked(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_sessionGetLocked(id); });
}

bool ScriptBridge::sessionGetConnected(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_sessionGetConnected(id); });
}

bool ScriptBridge::sessionGetLogging(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_sessionGetLogging(id); });
}

int ScriptBridge::sessionLock(const QString &password, int lockAllSessions, int id)
{
    return invokeOnUiThread(m_centralWidget, [this, &password, lockAllSessions, id] {
        return m_centralWidget->se_sessionLock(password, lockAllSessions, id);
    });
}

int ScriptBridge::sessionUnlock(const QString &password, int lockAllSessions, int id)
{
    return invokeOnUiThread(m_centralWidget, [this, &password, lockAllSessions, id] {
        return m_centralWidget->se_sessionUnlock(password, lockAllSessions, id);
    });
}

int ScriptBridge::sessionConnect(const QString &command, int id)
{
    invokeOnUiThread(m_centralWidget, [this, &command, id] {
        m_centralWidget->se_sessionConnect(command, id);
    });
    return 0;
}

void ScriptBridge::sessionDisconnect(int id)
{
    invokeOnUiThread(m_centralWidget, [this, id] { m_centralWidget->se_sessionDisconnect(id); });
}

void ScriptBridge::sessionLog(int enable, int id)
{
    invokeOnUiThread(m_centralWidget, [this, enable, id] { m_centralWidget->se_sessionLog(enable, id); });
}

int ScriptBridge::tabGetNumber(int id) const
{
    return invokeOnUiThread(m_centralWidget, [this, id] { return m_centralWidget->se_tabGetnumber(id); });
}

int ScriptBridge::tabCheckScreenId(int tabId, int screenId) const
{
    return invokeOnUiThread(m_centralWidget, [this, tabId, screenId] {
        return m_centralWidget->se_tabCheckScreenId(tabId, screenId);
    });
}

void ScriptBridge::tabActivate(int tabId, int screenId)
{
    invokeOnUiThread(m_centralWidget, [this, tabId, screenId] {
        m_centralWidget->se_tabActivate(tabId, screenId);
    });
}

int ScriptBridge::runSpecialCommand(const QString &command)
{
    if (command == "AskQuardShow") {
        m_specialCommandResult = "Thank you use QuardCRT, Have a nice day!";
        invokeOnUiThread(m_centralWidget, [this] {
            QMessageBox::information(m_centralWidget, "QuardCRT", m_specialCommandResult);
        });
        return 0;
    }
    if (command == "QuardSOnly") {
        invokeOnUiThread(m_centralWidget, [this] {
            SpecialDialog dialog;
            dialog.setObjectName("MyDialog");
            dialog.exec();
        });
        return 0;
    }
    if (command == "AskQuard") {
        m_specialCommandResult = "Thank you use QuardCRT, Have a nice day!";
        return 0;
    }
    return -1;
}

QString ScriptBridge::specialCommandResult() const
{
    return m_specialCommandResult;
}
