/*
    SPDX-FileCopyrightText: 2014 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window // for Screen

import org.kde.kirigami as Kirigami
import org.kde.plasma.workspace.components as WorkspaceC

Item {
    id: wallpaperFader
    property Item clock
    property Item mainStack
    property Item footer

    property bool alwaysShowClock: false

    state: "on"

    WorkspaceC.BackdropWindow {
        id: backdropWindow
        screenName: wallpaperFader.Screen.name
        color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.6)
        layer: WorkspaceC.BackdropWindow.Layer.Top
        blurEnabled: true
        scope: "wallpaper-fader"
    }

    states: [
        State {
            name: "on"
            PropertyChanges {
                backdropWindow.visible: true
                mainStack.opacity: 1
                clock.shadow.opacity: 0
                clock.opacity: 1
            }
            PropertyChanges {
                target: footer
                opacity: 1
            }
        },
        State {
            name: "off"
            PropertyChanges {
                mainStack.opacity: 0
                backdropWindow.visible: false
                clock.shadow.opacity: wallpaperFader.alwaysShowClock ? 1 : 0
                clock.opacity: wallpaperFader.alwaysShowClock ? 1 : 0
            }
            PropertyChanges {
                target: footer
                opacity: 0
            }
        }
    ]
    transitions: [
        Transition {
            from: "off"
            to: "on"
            //Note: can't use animators as they don't play well with parallelanimations
            NumberAnimation {
                targets: [wallpaperFader.mainStack, wallpaperFader.footer, wallpaperFader.clock]
                property: "opacity"
                duration: Kirigami.Units.veryLongDuration
                easing.type: Easing.InOutQuad
            }
        },
        Transition {
            from: "on"
            to: "off"
            NumberAnimation {
                targets: [wallpaperFader.mainStack, wallpaperFader.footer, wallpaperFader.clock]
                property: "opacity"
                duration: Kirigami.Units.veryLongDuration
                easing.type: Easing.InOutQuad
            }
        }
    ]
}
