/*
    SPDX-FileCopyrightText: 2013 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2014 Sebastian Kügler <sebas@kde.org>
    SPDX-FileCopyrightText: 2014 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Window

Item {
    id: root

    property alias color: backgroundRect.color
    property bool blur: false
    required property url source
    property int fillMode
    required property size sourceSize

    /**
     * This defines the item that will be blurred and used in the background
     */
    property var blurSource
    readonly property bool blurEnabled: root.blur
        && (root.fillMode === Image.PreserveAspectFit || root.fillMode === Image.Pad)

    layer.enabled: StackView.status !== StackView.Active && StackView.status !== StackView.Deactivating

    Rectangle {
        id: backgroundRect
        anchors.fill: parent
        color: "black"
        z: -2
        // The exitAnimation takes 500ms longer than the enterAnimation,
        // so we cannot rely on StackView.status but have to resort to the StackView animating at all (busy).
        visible: (root.StackView.view?.busy ?? false) || Window.window?.color !== color
    }

    Loader {
        anchors.fill: parent
        active: root.blurEnabled
        visible: active
        z: 0
        source: "BlurComponent.qml"
    }
}
