/*
 *    SPDX-FileCopyrightText: 2013 David Edmundson <davidedmundson@kde.org>
 *    SPDX-FileCopyrightText: 2014 Eike Hein <hein@kde.org>
 *    SPDX-FileCopyrightText: 2021 Mikel Johnson <mikel5764@gmail.com>
 *    SPDX-FileCopyrightText: 2022 Nate Graham <nate@kde.org>
 *    SPDX-FileCopyrightText: 2022 ivan tkachenko <me@ratijas.tk>
 *
 *    SPDX-License-Identifier: GPL-2.0-or-later
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2

import org.kde.kirigami as Kirigami

Kirigami.FormEntry {
    property alias format: appNameFormat.currentIndex
    title: i18ndc("libkicker", "@label:listbox", "Show applications as:")
    contentItem: QQC2.ComboBox {
        id: appNameFormat

        model: [
            i18ndc("libkicker", "@item:inlistbox", "Name only"),
            i18ndc("libkicker", "@item:inlistbox", "Description only"),
            i18ndc("libkicker", "@item:inlistbox", "Name (Description)"),
            i18ndc("libkicker", "@item:inlistbox", "Description (Name)")
        ]
    }
}
