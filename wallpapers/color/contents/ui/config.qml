/*
    SPDX-FileCopyrightText: 2013 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2014 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kquickcontrols as KQuickControls
import org.kde.kirigami as Kirigami

Kirigami.Form {
    id: root

    property alias cfg_Color: colorButton.color
    // wallpaper configuration API properties, should be defined even if unused
    property Kirigami.FormAlignmentGroup formAlignmentGroup: null
    property var configDialog
    property var wallpaperConfiguration

    Kirigami.FormAlignmentGroup.group: formAlignmentGroup

    Kirigami.FormGroup {
        Kirigami.FormEntry {
            title: i18ndc("plasma_wallpaper_org.kde.color", "@action:button prefix for colorButton", "Color:")
            contentItem: KQuickControls.ColorButton {
                id: colorButton
                dialogTitle: i18ndc("plasma_wallpaper_org.kde.color", "@title:window dialog title", "Select Background Color")
                Accessible.name: i18ndc("plasma_wallpaper_org.kde.color", "@action:button accessible", "Select Color")
                Accessible.description: i18ndc("plasma_wallpaper_org.kde.color", "@info accessible", "Currently selected: %1", colorButton.color)
            }
        }
    }
}
