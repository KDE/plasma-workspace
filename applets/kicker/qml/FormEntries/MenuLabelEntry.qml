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

import org.kde.plasma.core as PlasmaCore
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid

Kirigami.FormEntry {
    id: labelEntry
    property string labelText: menuLabel.text

    title: i18ndc("libkicker", "@label:textbox", "Text label:")
    enabled: Plasmoid.formFactor !== PlasmaCore.Types.Vertical
    contentItem: Kirigami.ActionTextField {
        id: menuLabel
        text: labelEntry.labelText
        placeholderText: i18ndc("libkicker", "@info:placeholder", "Type here to add a text label")
        onEditingFinished: {
            labelEntry.labelText = menuLabel.text
        }
        rightActions: QQC2.Action {
            icon.name: "edit-clear"
            enabled: menuLabel.text !== ""
            text: i18ndc("libkicker", "@action:button", "Reset menu label")
            onTriggered: {
                menuLabel.clear()
                labelEntry.labelText = ""
            }
        }
    }
    trailingItems: [
        Kirigami.ContextualHelpButton {
            toolTipText: i18ndc("libkicker", "@info:usagetip", "You can use basic html markup, like <tt>&&lt;b&&gt;</tt> to make text <b>bold</b>. To use an actual &&lt; character, type <tt>&&amp;lt;</tt>")
        }
    ]
    subtitle: enabled ? "" : i18ndc("libkicker", "@info", "A text label cannot be set when the Panel is vertical.")
}
