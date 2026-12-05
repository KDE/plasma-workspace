/*
    SPDX-FileCopyrightText: 2024 Niccolò Venerandi <niccolo@venerandi.com>
    SPDX-FileCopyrightText: 2026 Onat Ribar <onatribar@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Effects

import org.kde.kirigami as Kirigami
import org.kde.plasma.workspace.timezoneselector as Workspace
import org.kde.kirigamiaddons.formcard as FormCard

/**
 * @brief An element that shows all available timezones through a map and comboboxes, and allows you to select one.
 * @inherit QtQuick.Item
 */
Item {
    id: root

    implicitHeight: Kirigami.Settings.isMobile ? mobileFormCard.implicitHeight : 0

//BEGIN properties
    /**
    * @brief This property holds the selected timezone.
    *
    * This timezone will be highlighted on the map and shown
    * in the comboboxes. You can both read and write to this
    * property.
    * @property string selectedTimeZone
    */
    property string selectedTimeZone: ""
    /**
     * @brief This property holds the currently hovered timezone.
     *
     * This is a read-only property that allows you to know
     * which timezone the user is hovering.
     */
    readonly property string hoveredTimeZone: desktopLoader.item?.hoveredTimeZone ?? ""

    /**
     * @brief Whether a frame should be shown around the map.
     *
     * When true, the map is given rounded corners, a border line, and a shadow.
     * This is intended for use as a floating UI element.
     *
     * When false, the map corners are square and there is an underline separating
     * the map from the time zone selector combobox. This is intended for use
     * where the component hugs the bounds of its parent view.
     *
     * @note This has no effect in mobile mode, which does not show a map.
     */
    property bool framed: true

    /**
     * @brief The horizontal padding of the region selection combo boxes.
     *
     * @note This has no effect in mobile mode, which does not show a map.
     */
    property real comboHorizontalPadding: 0
//END properties

    readonly property var availableTimeZones: Workspace.TimeZoneUtils.availableTimeZoneIds()
    property var areasByRegion: {
        const result = {}

        availableTimeZones.forEach(str => {
            let tzid = String(str)
            if (tzid.includes('/')) {

                let [prefix, suffix] = root.split(tzid)

                if (!result[prefix]) {
                    result[prefix] = []
                }

                result[prefix].push(suffix)
            }
        });

        return result
    }
    property var regionsModel: Object.keys(areasByRegion)
    readonly property list<string> selectedZoneParts: root.split(root.selectedTimeZone)

    // This is to convert between the technical name of a timezone,
    // e.g. something/some_thing, to one we can display in the UI.
    // Note that doing this only to the displayText would only
    // apply it to the selected element, all other items in the combobox
    // would remain "technical"
    // HACK: Replace .split(X).join(Y) with .replaceAll(X, Y) as soon
    // as Javascript implements that.
    function understandable(id: string): string {
        return id.split("/").join(", ").split("_").join(" ")
    }
    function technical(id: string): string {
        return id.split(", ").join("/").split(" ").join("_")
    }
    // This splits "a/b/c_d" to ["a", "b, c d"]
    function split(id: string): list<string> {
        const i = id.indexOf("/")
        return i < 0 ? ["", ""] : [root.understandable(id.slice(0, i)), root.understandable(id.slice(i + 1))]
    }

    // On mobile, show stacked FormCard comboboxes without the map.
    FormCard.FormCard {
        id: mobileFormCard
        visible: Kirigami.Settings.isMobile
        width: parent.width

        FormCard.FormComboBoxDelegate {
            id: mobileRegionComboBox

            property string chooseText: i18ndc("plasmashellprivateplugin", "Placeholder for empty time zone combobox selector", "Choose…")

            text: i18ndc("plasmashellprivateplugin", "@label:listbox In the context of time zone selection", "Region:")
            model: [chooseText, ...regionsModel]

            currentIndex: Math.max(model.indexOf(root.selectedZoneParts[0]), 0)

            onActivated: {
                if (mobileRegionComboBox.currentText === chooseText) return;
                if (mobileRegionComboBox.currentText !== root.split(root.selectedTimeZone)[0]) {
                    let locations = root.areasByRegion[mobileRegionComboBox.currentText]
                    if (locations.length > 0) {
                        const technicalRegion = root.technical(mobileRegionComboBox.currentText)
                        const technicalLocation = root.technical(locations[0])
                        root.selectedTimeZone = technicalRegion + '/' + technicalLocation
                    }
                }
            }
        }

        FormCard.FormComboBoxDelegate {
            id: mobileLocationComboBox

            visible: mobileRegionComboBox.currentText !== mobileRegionComboBox.chooseText
            text: i18ndc("plasmashellprivateplugin", "@label:listbox In the context of time zone selection", "Time zone:")

            function syncSelection(): void {
                const locations = root.areasByRegion[root.selectedZoneParts[0]] ?? []
                model = locations
                currentIndex = locations.indexOf(root.selectedZoneParts[1])
            }

            Component.onCompleted: syncSelection()

            Connections {
                target: root
                function onSelectedZonePartsChanged() {
                    mobileLocationComboBox.syncSelection()
                }
            }

            onActivated: {
                root.selectedTimeZone = root.technical(mobileRegionComboBox.currentText) + '/' + root.technical(mobileLocationComboBox.currentText)
            }
        }
    }

    Loader {
        id: desktopLoader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        height: root.framed && item ? Math.min(root.height, item.implicitHeight) : root.height
        active: !Kirigami.Settings.isMobile
        sourceComponent: ColumnLayout {
            id: desktopLayout

            readonly property string hoveredTimeZone: mapView.hoveredTimeZone
            property bool selectingFromMap: false

            spacing: Kirigami.Units.largeSpacing

            Connections {
                target: root
                function onSelectedTimeZoneChanged(): void {
                    if (!desktopLayout.selectingFromMap) {
                        mapView.focusSelection()
                    }
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                position: root.framed ? Kirigami.InlineMessage.Inline : Kirigami.InlineMessage.Header
                text: i18ndc("plasmashellprivateplugin", "@info", "The currently selected time zone is not available for visualization on this map")
                visible: root.selectedTimeZone !== "" && !mapView.hasSelectedRegion
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Kirigami.AbstractCard {
                    id: card
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: Math.max(0, availableWidth) / mapView.mapAspectRatio + topPadding + bottomPadding
                    padding: root.framed ? 1 : 0
                    background.visible: root.framed

                    Rectangle {
                        id: maskRect
                        layer.enabled: mapView.layer.enabled
                        width: mapView.width
                        height: mapView.height
                        radius: ((card.background as Kirigami.ShadowedRectangle)?.radius ?? 0) + 1
                        visible: false
                    }

                    contentItem: TimeZoneMapView {
                        id: mapView

                        layer.enabled: root.framed && GraphicsInfo.api !== GraphicsInfo.Software
                        layer.effect: MultiEffect {
                            maskEnabled: true
                            maskSource: maskRect
                        }

                        selectedTimeZone: root.selectedTimeZone
                        selectedCity: root.selectedZoneParts[1]
                        onTimeZoneSelected: timeZone => {
                            desktopLayout.selectingFromMap = true
                            root.selectedTimeZone = timeZone
                            desktopLayout.selectingFromMap = false
                        }
                    }
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                    visible: !root.framed
                }
            }

            RowLayout {
                Layout.leftMargin: root.comboHorizontalPadding
                Layout.rightMargin: root.comboHorizontalPadding
                spacing: Kirigami.Units.largeSpacing
                QQC2.Label {
                    text: i18ndc("plasmashellprivateplugin", "@label:listbox In the context of time zone selection", "Region:")
                    textFormat: Text.PlainText
                }

                QQC2.ComboBox {
                    id: regionComboBox
                    Layout.fillWidth: true
                    model: [chooseText, ...root.regionsModel]

                    property string chooseText: i18ndc("plasmashellprivateplugin", "Placeholder for empty time zone combobox selector", "Choose…")

                    displayText: currentText

                    Accessible.name: i18nd("plasmashellprivateplugin", "Timezone region selector")

                    currentValue: root.regionsModel.includes(root.selectedZoneParts[0]) ? root.selectedZoneParts[0] : chooseText

                    onActivated: {
                        if (regionComboBox.currentText === chooseText) return;
                        if (regionComboBox.currentText !== root.split(root.selectedTimeZone)[0]) {
                            let locations = root.areasByRegion[regionComboBox.currentText]
                            locationComboBox.forceActiveFocus();
                            if (locations.length > 0) {
                                const technicalRegion = root.technical(regionComboBox.currentText)
                                const technicalLocation = root.technical(locations[0])
                                root.selectedTimeZone = technicalRegion + '/' + technicalLocation
                            }
                            locationComboBox.popup.visible = true
                        }
                    }
                }

                QQC2.Label {
                    text: i18ndc("plasmashellprivateplugin", "@label:listbox In the context of time zone selection", "Time zone:")
                    visible: locationComboBox.visible
                    textFormat: Text.PlainText
                }

                QQC2.ComboBox {
                    id: locationComboBox
                    Layout.fillWidth: true

                    visible: regionComboBox.currentText !== regionComboBox.chooseText
                    displayText: currentText

                    Accessible.name: i18nd("plasmashellprivateplugin", "Timezone location selector")

                    model: root.areasByRegion[root.selectedZoneParts[0]] ?? []
                    currentValue: root.selectedZoneParts[1]

                    onActivated: {
                        root.selectedTimeZone = root.technical(regionComboBox.currentText) + '/' + root.technical(locationComboBox.currentText)
                    }
                }
            }
        }
    }
}
