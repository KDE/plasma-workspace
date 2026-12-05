/*
    SPDX-FileCopyrightText: 2014 Daniel Vrátil <dvratil@redhat.com>
    SPDX-FileCopyrightText: 2020 Andrey Butirsky <butirsky@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.workspace.keyboardlayout

MouseArea {
    property alias keyboardLayout: keyboardLayoutInstance
    readonly property bool hasMultipleKeyboardLayouts: keyboardLayoutInstance.layoutsList.length > 1
    readonly property var layoutNames: keyboardLayoutInstance.layoutsList.length ? keyboardLayoutInstance.layoutsList[keyboardLayoutInstance.layout]
                                                                         : { shortName: "", displayName: "", longName: "" }

    onClicked: keyboardLayoutInstance.switchToNextLayout()

    property int wheelDelta: 0

    onWheel: wheel => {
        // Magic number 120 for common "one click"
        // See: https://qt-project.org/doc/qt-5/qml-qtquick-wheelevent.html#angleDelta-prop
        wheelDelta += (wheel.inverted ? -1 : 1) * (wheel.angleDelta.y ? wheel.angleDelta.y : wheel.angleDelta.x);
        while (wheelDelta >= 120) {
            wheelDelta -= 120;
            keyboardLayoutInstance.switchToPreviousLayout();
        }
        while (wheelDelta <= -120) {
            wheelDelta += 120;
            keyboardLayoutInstance.switchToNextLayout();
        }
    }

    KeyboardLayout {
        id: keyboardLayoutInstance
    }
}
