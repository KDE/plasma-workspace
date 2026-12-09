/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 */

import QtQuick

import org.kde.kirigami as Kirigami

QtObject {
    id: root

    required property Item source
    property bool ready: false
    readonly property color accentColor: ready && __imageColors.palette.length > 0 ? __imageColors.dominant : "transparent"

    function update() {
        ready = false;
        __imageColors.update();
    }

    property Kirigami.ImageColors __imageColors: Kirigami.ImageColors {
        source: root.source

        readonly property color backgroundColor: Kirigami.Theme.backgroundColor
        readonly property color textColor: Kirigami.Theme.textColor

        Kirigami.Theme.inherit: false
        Kirigami.Theme.backgroundColor: backgroundColor
        Kirigami.Theme.textColor: textColor

        onBackgroundColorChanged: Qt.callLater(root.update)
        onTextColorChanged: Qt.callLater(root.update)
        onPaletteChanged: root.ready = true
    }
}
