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

import org.kde.kirigami as Kirigami
import org.kde.plasma.private.kicker as Kicker

Kirigami.FormEntry {
    property alias iconName: iconButton.iconName
    property alias hasLabelText: iconButton.hasLabelText
    property alias widgetName: iconButton.widgetName

    title: i18ndc("libkicker", "@label prefix for icon-only button", "Icon:")
    contentItem: Kicker.IconButton {
        id: iconButton
    }
}
