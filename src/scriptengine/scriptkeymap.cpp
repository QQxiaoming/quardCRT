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
#include "scriptkeymap.h"

#include <QMap>

namespace ScriptKeyMap {

QList<Qt::Key> fromNames(const QStringList &names)
{
    static const QMap<QString, Qt::Key> keyMap = {
        {"F1", Qt::Key_F1}, {"F2", Qt::Key_F2}, {"F3", Qt::Key_F3},
        {"F4", Qt::Key_F4}, {"F5", Qt::Key_F5}, {"F6", Qt::Key_F6},
        {"F7", Qt::Key_F7}, {"F8", Qt::Key_F8}, {"F9", Qt::Key_F9},
        {"F10", Qt::Key_F10}, {"F11", Qt::Key_F11}, {"F12", Qt::Key_F12},
        {"Space", Qt::Key_Space}, {"Return", Qt::Key_Return},
        {"Enter", Qt::Key_Enter}, {"Tab", Qt::Key_Tab},
        {"Backtab", Qt::Key_Backtab}, {"Backspace", Qt::Key_Backspace},
        {"Delete", Qt::Key_Delete}, {"Del", Qt::Key_Delete},
        {"Insert", Qt::Key_Insert}, {"Escape", Qt::Key_Escape},
        {"Up", Qt::Key_Up}, {"Down", Qt::Key_Down}, {"Left", Qt::Key_Left},
        {"Right", Qt::Key_Right}, {"Home", Qt::Key_Home}, {"End", Qt::Key_End},
        {"PageUp", Qt::Key_PageUp}, {"PageDown", Qt::Key_PageDown},
        {"Shift", Qt::Key_Shift}, {"Control", Qt::Key_Control},
        {"Ctrl", Qt::Key_Control}, {"Alt", Qt::Key_Alt}, {"Meta", Qt::Key_Meta},
        {"0", Qt::Key_0}, {"1", Qt::Key_1}, {"2", Qt::Key_2},
        {"3", Qt::Key_3}, {"4", Qt::Key_4}, {"5", Qt::Key_5},
        {"6", Qt::Key_6}, {"7", Qt::Key_7}, {"8", Qt::Key_8}, {"9", Qt::Key_9},
        {"A", Qt::Key_A}, {"B", Qt::Key_B}, {"C", Qt::Key_C},
        {"D", Qt::Key_D}, {"E", Qt::Key_E}, {"F", Qt::Key_F},
        {"G", Qt::Key_G}, {"H", Qt::Key_H}, {"I", Qt::Key_I},
        {"J", Qt::Key_J}, {"K", Qt::Key_K}, {"L", Qt::Key_L},
        {"M", Qt::Key_M}, {"N", Qt::Key_N}, {"O", Qt::Key_O},
        {"P", Qt::Key_P}, {"Q", Qt::Key_Q}, {"R", Qt::Key_R},
        {"S", Qt::Key_S}, {"T", Qt::Key_T}, {"U", Qt::Key_U},
        {"V", Qt::Key_V}, {"W", Qt::Key_W}, {"X", Qt::Key_X},
        {"Y", Qt::Key_Y}, {"Z", Qt::Key_Z},
    };

    QList<Qt::Key> keys;
    keys.reserve(names.size());
    for (const QString &name : names) {
        keys.append(keyMap.value(name, Qt::Key_unknown));
    }
    return keys;
}

}
