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
#include <QHeaderView>
#include <QKeySequence>
#include <QDebug>
#include <QPushButton>
#include "KeyboardTranslator.h"
#include "keymapmanager.h"
#include "globalsetting.h"
#include "ui_keymapmanager.h"

#if defined(Q_OS_WIN)
#if defined(Q_CC_MSVC)
QString keyMapManager::defaultKeyBinding = "windows_conpty";
#else
QString keyMapManager::defaultKeyBinding = "windows_winpty";
#endif
#elif defined(Q_OS_MAC)
QString keyMapManager::defaultKeyBinding = "macos_default";
#else
QString keyMapManager::defaultKeyBinding = "linux_default";
#endif

keyMapManager::keyMapManager(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::keyMapManager)
{
    ui->setupUi(this);
    
    ui->tableKeyBindings->verticalHeader()->setVisible(false);
    ui->tableKeyBindings->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    ui->tableKeyBindings->horizontalHeader()->setStretchLastSection(true);
    ui->tableKeyBindings->setColumnWidth(0, 130);
    ui->tableKeyBindings->setColumnWidth(1, 200);
    ui->tableKeyBindings->setColumnWidth(2, 220);

    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &keyMapManager::buttonBoxAccepted);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &keyMapManager::buttonBoxRejected);
    connect(ui->comboBoxKeyBinding, &QComboBox::currentTextChanged,
            this, &keyMapManager::updateKeyBindings);
    connect(ui->lineEditFilter, &QLineEdit::textChanged,
            this, &keyMapManager::filterKeyBindings);
}

void keyMapManager::updateKeyBindings(const QString &keyBinding)
{
    ui->tableKeyBindings->setSortingEnabled(false);
    ui->tableKeyBindings->setRowCount(0);
    ui->labelDescription->clear();
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

    if(keyBinding.isEmpty()) {
        return;
    }

    const KeyboardTranslator *translator = KeyboardTranslatorManager::instance()->findTranslator(keyBinding);
    if(!translator) {
        ui->labelDescription->setText(tr("Unable to load keyboard mapping: %1").arg(keyBinding));
        qWarning() << "Unable to load keyboard mapping:" << keyBinding;
        return;
    }

    ui->labelDescription->setText(translator->description());
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
    const auto entries = translator->entries();
    ui->tableKeyBindings->setRowCount(entries.size());
    for(qsizetype row = 0; row < entries.size(); ++row) {
        const auto &entry = entries.at(row);
        QStringList modifiers;
        const auto addModifier = [&](Qt::KeyboardModifier flag, const QString &name) {
            if(entry.modifierMask() & flag) {
                modifiers.append(entry.modifiers() & flag ? tr("%1 pressed").arg(name) : tr("%1 released").arg(name));
            }
        };
        addModifier(Qt::ShiftModifier, QStringLiteral("Shift"));
#ifdef Q_OS_MAC
        addModifier(Qt::ControlModifier, tr("Command"));
        addModifier(Qt::MetaModifier, tr("Control"));
#else
        addModifier(Qt::ControlModifier, QStringLiteral("Ctrl"));
        addModifier(Qt::MetaModifier, QStringLiteral("Meta"));
#endif
        addModifier(Qt::AltModifier, QStringLiteral("Alt"));
        addModifier(Qt::KeypadModifier, tr("Keypad"));

        QStringList states;
        const auto addState = [&](KeyboardTranslator::State flag, const QString &name) {
            if(entry.stateMask() & flag) {
                states.append(entry.state() & flag ? tr("%1 enabled").arg(name) : tr("%1 disabled").arg(name));
            }
        };
        addState(KeyboardTranslator::NewLineState, tr("Newline mode"));
        addState(KeyboardTranslator::AnsiState, tr("ANSI mode"));
        addState(KeyboardTranslator::CursorKeysState, tr("Application cursor keys"));
        addState(KeyboardTranslator::AlternateScreenState, tr("Alternate screen"));
        addState(KeyboardTranslator::AnyModifierState, tr("Any modifier"));
        addState(KeyboardTranslator::ApplicationKeypadState, tr("Application keypad"));

        QString result;
        switch(entry.command()) {
        case KeyboardTranslator::EraseCommand: result = tr("Erase"); break;
        case KeyboardTranslator::ScrollPageUpCommand: result = tr("Scroll up one page"); break;
        case KeyboardTranslator::ScrollPageDownCommand: result = tr("Scroll down one page"); break;
        case KeyboardTranslator::ScrollLineUpCommand: result = tr("Scroll up one line"); break;
        case KeyboardTranslator::ScrollLineDownCommand: result = tr("Scroll down one line"); break;
        case KeyboardTranslator::ScrollLockCommand: result = tr("Toggle scroll lock"); break;
        case KeyboardTranslator::ScrollUpToTopCommand: result = tr("Scroll to top"); break;
        case KeyboardTranslator::ScrollDownToBottomCommand: result = tr("Scroll to bottom"); break;
        default: {
            const QByteArray text = entry.text();
            for(unsigned char ch : text) {
                switch(ch) {
                case 27: result += QStringLiteral("\\E"); break;
                case 8: result += QStringLiteral("\\b"); break;
                case 12: result += QStringLiteral("\\f"); break;
                case 9: result += QStringLiteral("\\t"); break;
                case 13: result += QStringLiteral("\\r"); break;
                case 10: result += QStringLiteral("\\n"); break;
                case '\\': result += QStringLiteral("\\\\"); break;
                default:
                    if(ch >= 32 && ch <= 126) {
                        result += QLatin1Char(ch);
                    } else {
                        result += QStringLiteral("\\x%1").arg(ch, 2, 16, QLatin1Char('0'));
                    }
                }
            }
            break;
        }
        }

        const QString values[] = {
            QKeySequence(entry.keyCode()).toString(QKeySequence::NativeText),
            modifiers.join(tr(", ")),
            states.join(tr(", ")),
            result
        };
        for(int column = 0; column < 4; ++column) {
            auto *item = new QTableWidgetItem(values[column]);
            item->setToolTip(values[column]);
            ui->tableKeyBindings->setItem(static_cast<int>(row), column, item);
        }
    }
    ui->tableKeyBindings->setSortingEnabled(true);
    filterKeyBindings(ui->lineEditFilter->text());
}

void keyMapManager::filterKeyBindings(const QString &filter)
{
    for(int row = 0; row < ui->tableKeyBindings->rowCount(); ++row) {
        bool matches = filter.isEmpty();
        for(int column = 0; !matches && column < ui->tableKeyBindings->columnCount(); ++column) {
            matches = ui->tableKeyBindings->item(row, column)->text().contains(filter, Qt::CaseInsensitive);
        }
        ui->tableKeyBindings->setRowHidden(row, !matches);
    }
}

keyMapManager::~keyMapManager()
{
    delete ui;
}

void keyMapManager::setAvailableKeyBindings(QStringList keyBindings)
{
    ui->comboBoxKeyBinding->clear();
    ui->comboBoxKeyBinding->addItems(keyBindings);

    GlobalSetting settings;
    settings.beginGroup("Global/keyMapManager");
    if((settings.contains("keyBinding")) &&(keyBindings.contains(settings.value("keyBinding").toString()))) {
        ui->comboBoxKeyBinding->setCurrentText(settings.value("keyBinding").toString());
    } else {
        ui->comboBoxKeyBinding->setCurrentText(defaultKeyBinding);
        settings.setValue("keyBinding", defaultKeyBinding);
    }
    settings.endGroup();
}

QString keyMapManager::getCurrentKeyBinding(void)
{
    return ui->comboBoxKeyBinding->currentText();
}

void keyMapManager::buttonBoxAccepted(void)
{
    GlobalSetting settings;
    settings.beginGroup("Global/keyMapManager");
    settings.setValue("keyBinding", ui->comboBoxKeyBinding->currentText());
    settings.endGroup();
    emit keyBindingChanged(ui->comboBoxKeyBinding->currentText());
    QDialog::accept();
}

void keyMapManager::buttonBoxRejected(void)
{
    GlobalSetting settings;
    ui->comboBoxKeyBinding->setCurrentText(settings.value("Global/keyMapManager/keyBinding", defaultKeyBinding).toString());
    QDialog::reject();
}

void keyMapManager::showEvent(QShowEvent *event)
{
    ui->retranslateUi(this);
    updateKeyBindings(ui->comboBoxKeyBinding->currentText());
    QDialog::showEvent(event);
}
