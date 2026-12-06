/*
    SPDX-FileCopyrightText: 2026 Peder Bergan <contact@pederbe.dev>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.workspace.timezoneselector as Workspace

Rectangle {
    id: root

    required property string selectedTimeZone
    required property string selectedCity
    readonly property bool hasSelectedRegion: map.hasSelectedRegion
    readonly property bool hasSelectedPosition: map.selectedPosition.x >= 0
    readonly property string hoveredTimeZone: map.timeZoneAt(map.hoveredPosition)

    signal timeZoneSelected(string timeZone)

    readonly property real mapAspectRatio: map.implicitWidth / map.implicitHeight

    function focusSelection(): void {
        viewport.selectionFocusPending = true
        Qt.callLater(viewport.updatePosition)
    }

    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor

    Flickable {
        id: viewport

        property real zoom: 1
        property bool selectionFocusPending: true
        readonly property real maximumZoom: 4
        readonly property real fitWidth: Math.min(width, height * root.mapAspectRatio)

        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: Math.max(width, mapArea.width)
        contentHeight: Math.max(height, mapArea.height)
        interactive: contentWidth > width || contentHeight > height

        onWidthChanged: Qt.callLater(updatePosition)
        onHeightChanged: Qt.callLater(updatePosition)
        Component.onCompleted: Qt.callLater(updatePosition)

        function positionAt(x: real, y: real): void {
            contentX = Math.min(Math.max(x, 0), contentWidth - width)
            contentY = Math.min(Math.max(y, 0), contentHeight - height)
        }

        function zoomAt(factor: real, origin: point): void {
            if (mapArea.width <= 0 || mapArea.height <= 0) {
                return
            }
            const nextZoom = Math.min(Math.max(zoom * factor, 1), maximumZoom)
            if (nextZoom === zoom) {
                return
            }
            const x = (contentX + origin.x - mapArea.x) / mapArea.width
            const y = (contentY + origin.y - mapArea.y) / mapArea.height
            cancelFlick()
            zoom = nextZoom
            positionAt(mapArea.x + x * mapArea.width - origin.x, mapArea.y + y * mapArea.height - origin.y)
        }

        function updatePosition(): void {
            if (width <= 0 || height <= 0) {
                return
            }

            const focus = selectionFocusPending
            selectionFocusPending = false
            if (focus && !root.hasSelectedPosition) {
                cancelFlick()
                zoom = 1
                positionAt(0, 0)
                return
            }
            if (!root.hasSelectedPosition) {
                return
            }
            if (focus) {
                zoom = Math.max(zoom, 1.5)
            }

            const x = mapArea.x + marker.x + marker.width / 2
            const y = mapArea.y + marker.y + marker.height / 2
            if (focus || x < contentX || x > contentX + width || y < contentY || y > contentY + height) {
                cancelFlick()
                positionAt(x - width / 2, y - height / 2)
            }
        }

        WheelHandler {
            id: zoomWheel
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => viewport.zoomAt(Math.pow(1.25, event.angleDelta.y / 120), zoomWheel.point.position)
        }

        PinchHandler {
            id: pinch
            target: null
            onScaleChanged: delta => viewport.zoomAt(delta, pinch.centroid.position)
        }

        Item {
            id: mapArea

            x: (viewport.contentWidth - width) / 2
            y: (viewport.contentHeight - height) / 2
            width: viewport.fitWidth * viewport.zoom
            height: width / root.mapAspectRatio

            function normalizedPosition(position: point): point {
                if (width <= 0 || height <= 0) {
                    return Qt.point(-1, -1)
                }
                return Qt.point(position.x / width, position.y / height)
            }

            Workspace.TimeZoneMap {
                id: map

                // Keep texture dimensions constant while zooming, including on HiDPI screens.
                width: implicitWidth / Screen.devicePixelRatio
                height: implicitHeight / Screen.devicePixelRatio
                scale: width > 0 ? mapArea.width / width : 1
                transformOrigin: Item.TopLeft
                selectedTimeZone: root.selectedTimeZone
                hoveredPosition: hover.hovered && !viewport.moving
                    ? mapArea.normalizedPosition(hover.point.position)
                    : Qt.point(-1, -1)
                hoverColor: root.Kirigami.Theme.highlightColor

                onSelectedPositionChanged: Qt.callLater(viewport.updatePosition)
            }

            Rectangle {
                id: marker
                visible: root.hasSelectedPosition
                width: Kirigami.Units.smallSpacing * 3
                height: width
                x: map.selectedPosition.x * mapArea.width - width / 2
                y: map.selectedPosition.y * mapArea.height - height / 2
                radius: width / 2
                color: root.Kirigami.Theme.activeTextColor
                border.width: 2
                // The generated map backgrounds are light in either color scheme.
                border.color: Kirigami.ColorUtils.brightnessForColor(root.Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
                    ? root.Kirigami.Theme.backgroundColor
                    : root.Kirigami.Theme.textColor
            }

            Kirigami.Badge {
                visible: marker.visible
                x: Math.max(0, Math.min(marker.x + (marker.width - width) / 2, mapArea.width - width))
                y: marker.y > height + Kirigami.Units.smallSpacing
                    ? marker.y - height - Kirigami.Units.smallSpacing
                    : marker.y + marker.height + Kirigami.Units.smallSpacing
                text: root.selectedCity
            }

            HoverHandler {
                id: hover
            }

            TapHandler {
                onTapped: eventPoint => {
                    const position = mapArea.normalizedPosition(eventPoint.position)
                    if (marker.visible) {
                        const point = mapArea.mapToItem(marker, eventPoint.position)
                        const distance = Math.hypot(point.x - marker.radius, point.y - marker.radius)
                        if (distance <= marker.radius && map.shouldKeepSelectedTimeZoneAt(position)) {
                            return
                        }
                    }
                    const timeZone = map.timeZoneAt(position)
                    if (timeZone !== "") {
                        root.timeZoneSelected(timeZone)
                    }
                }
            }
        }
    }

    Kirigami.Badge {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Kirigami.Units.smallSpacing
        horizontalPadding: 2 * Kirigami.Units.smallSpacing
        verticalPadding: Kirigami.Units.smallSpacing
        customColor: Kirigami.Theme.backgroundColor
        font: Kirigami.Theme.smallFont
        implicitWidth: Math.ceil(creditLink.implicitWidth + leftPadding + rightPadding)
        width: {
            const spaceForCredit = parent.width - zoomControls.width - zoomControls.anchors.margins - anchors.margins - Kirigami.Units.smallSpacing
            return Math.max(0, Math.min(implicitWidth, spaceForCredit))
        }

        contentItem: Kirigami.UrlButton {
            id: creditLink
            text: i18ndc("plasmashellprivateplugin", "@info:credit", "© OpenStreetMap contributors")
            url: "https://www.openstreetmap.org/copyright"
            wrapMode: Text.Wrap
            normalColor: Kirigami.Theme.textColor
            Accessible.role: Accessible.Link
        }
    }

    RowLayout {
        id: zoomControls
        spacing: Kirigami.Units.smallSpacing
        anchors {
            right: parent.right
            bottom: parent.bottom
            margins: Kirigami.Units.largeSpacing
        }

        QQC2.Button {
            id: zoomInButton
            text: i18ndc("plasmashellprivateplugin", "@action:button", "Zoom in")
            display: QQC2.AbstractButton.IconOnly
            icon.name: "zoom-in-map-symbolic"
            enabled: viewport.zoom < viewport.maximumZoom
            onClicked: {
                const city = mapArea.mapToItem(viewport, marker.x + marker.width / 2, marker.y + marker.height / 2)
                const center = marker.visible && city.x >= 0 && city.x <= viewport.width && city.y >= 0 && city.y <= viewport.height
                    ? city
                    : Qt.point(viewport.width / 2, viewport.height / 2)
                viewport.zoomAt(1.5, center)
            }

            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered || visualFocus
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }

        QQC2.Button {
            id: zoomOutButton
            text: i18ndc("plasmashellprivateplugin", "@action:button", "Zoom out")
            display: QQC2.AbstractButton.IconOnly
            icon.name: "zoom-out-map-symbolic"
            enabled: viewport.zoom > 1
            onClicked: viewport.zoomAt(1 / 1.5, Qt.point(viewport.width / 2, viewport.height / 2))

            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered || visualFocus
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
