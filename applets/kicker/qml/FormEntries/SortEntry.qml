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
    property alias sorted: alphaSort.checked
    contentItem: QQC2.CheckBox {
        id: alphaSort
        text: i18ndc("libkicker", "@option:check", "Sort applications alphabetically")
    }

    trailingItems: [
        Kirigami.ContextualHelpButton {
            toolTipText: i18ndc("libkicker", "@info:whatsthis", "This doesn't affect how applications are sorted in either search results or the favorites page.")
        }
    ]
}
