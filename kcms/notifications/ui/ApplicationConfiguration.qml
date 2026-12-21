/*
    SPDX-FileCopyrightText: 2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2023 Ismael Asensio <isma.af@gmail.com>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQml.Models
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Dialogs

import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

import org.kde.private.kcms.notifications as Private

ColumnLayout {
    id: configColumn

    property alias rootIndex: eventsModel.rootIndex
    property var behaviorSettings: rootIndex ? kcm.behaviorSettings(rootIndex) : null
    property bool showOnlyEventsConfig: false

    readonly property string otherAppsId: "@other"
    readonly property bool eventsConfigVisible: desktopEntry !== otherAppsId

    readonly property string appDisplayName: rootIndex ? kcm.sourcesModel.data(rootIndex, Qt.DisplayRole) || "" : ""
    readonly property string appIconName: rootIndex ? kcm.sourcesModel.data(rootIndex, Qt.DecorationRole) || "" : ""
    readonly property string desktopEntry: rootIndex ? kcm.sourcesModel.data(rootIndex, Private.SourcesModel.DesktopEntryRole) || "" : ""

    spacing: 0

    function configureEvents(eventId: string): void {
        const idx = kcm.sourcesModel.indexOfEvent(eventsModel.rootIndex, eventId);
        if (!idx.valid) {
            return;
        }
        eventsList.currentIndex = idx.row;
        eventsList.positionViewAtIndex(idx.row, ListView.Contain);
        eventsList.forceActiveFocus();
        // This should be enough so that `currentItem` exists and it is updated to `currentIndex`
        // TODO: But we could make it actually fail-safe by binding it on the component.
        Qt.callLater(() => { eventsList.currentItem.expanded = true; });
    }

    // Top content
    Rectangle {
        Layout.fillWidth: true
        // Ensure background spans entire height when events config isn't shown.
        Layout.fillHeight: !configColumn.eventsConfigVisible
        implicitHeight: childrenRect.height

        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        color: Kirigami.Theme.backgroundColor

        ColumnLayout {
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
            }

            spacing: 0

            // App name and controls
            ColumnLayout {
                readonly property int marginsAndSpacings: Kirigami.Units.largeSpacing

                Layout.fillWidth: true
                Layout.margins: marginsAndSpacings
                visible: !configColumn.showOnlyEventsConfig

                spacing: marginsAndSpacings

                // App icon/name header
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter

                    spacing: Kirigami.Units.smallSpacing

                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        source: configColumn.appIconName
                    }

                    Kirigami.Heading {
                        level: 2
                        horizontalAlignment: Text.AlignLeft
                        text: configColumn.appDisplayName
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                }

                // Controls
                Kirigami.Form {
                    Layout.fillWidth: true
                    Kirigami.FormGroup {
                        Kirigami.FormEntry {
                            contentItem: QQC2.CheckBox {
                                id: showPopupsCheck
                                text: i18nc("@option:check", "Show popups")
                                checked: !!configColumn.behaviorSettings?.showPopups
                                onClicked: configColumn.behaviorSettings.showPopups = checked

                                KCM.SettingStateBinding {
                                    configObject: configColumn.behaviorSettings
                                    settingName: "ShowPopups"
                                }
                            }
                        }
                        Kirigami.FormEntry {
                            contentItem: QQC2.CheckBox {
                                leftPadding: mirrored ? 0 : showPopupsCheck.indicator.width + showPopupsCheck.spacing
                                rightPadding: mirrored ? showPopupsCheck.indicator.width + showPopupsCheck.spacing : 0
                                text: i18nc("@option:check", "Show in do not disturb mode")
                                checked: !!configColumn.behaviorSettings?.showPopupsInDndMode
                                onClicked: configColumn.behaviorSettings.showPopupsInDndMode = checked

                                KCM.SettingStateBinding {
                                    configObject: configColumn.behaviorSettings
                                    settingName: "ShowPopupsInDndMode"
                                    extraEnabledConditions: showPopupsCheck.checked
                                }
                            }
                        }
                        Kirigami.FormEntry {
                            contentItem: QQC2.CheckBox {
                                text: i18nc("@option:check", "Show in history")
                                checked: !!configColumn.behaviorSettings?.showInHistory
                                onClicked: configColumn.behaviorSettings.showInHistory = checked

                                KCM.SettingStateBinding {
                                    configObject: configColumn.behaviorSettings
                                    settingName: "ShowInHistory"
                                }
                            }
                        }
                        Kirigami.FormEntry {
                            contentItem: QQC2.CheckBox {
                                text: i18nc("@option:check", "Show notification badges")
                                checked: !!configColumn.behaviorSettings?.showBadges
                                onClicked: configColumn.behaviorSettings.showBadges = checked

                                KCM.SettingStateBinding {
                                    configObject: configColumn.behaviorSettings
                                    settingName: "ShowBadges"
                                    extraEnabledConditions: !!configColumn.desktopEntry && configColumn.desktopEntry !== configColumn.otherAppsId
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Kirigami.Separator {
        Layout.fillWidth: true
        visible: configColumn.eventsConfigVisible
    }

    // Per-events view
    QQC2.ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: configColumn.eventsConfigVisible

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        contentItem: ListView {
            id: eventsList

            clip: true

            headerPositioning: ListView.OverlayHeader
            header: Kirigami.InlineViewHeader {
                width: eventsList.width
                text: i18nc("@title:table Configure individual notification events in an app", "Configure Events")
                visible: eventsList.count > 0
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: eventsList.headerItem.height/2
                width: parent.width - Kirigami.Units.largeSpacing * 4
                text: i18nc("@info PlaceholderMessage if no events are registered", "This application does not support configuring notifications on a per-event basis");
                visible: eventsList.count === 0
            }

            model: DelegateModel {
                id: eventsModel
                model: kcm.sourcesModel

                delegate: QQC2.ItemDelegate {
                    id: eventDelegate

                    property bool expanded: false

                    width: eventsList.width

                    text: model?.display ?? ""

                    Keys.onSpacePressed: expandButton.clicked()
                    KeyNavigation.tab: expanded ? popupCheckBox : expandButton
                    down: false
                    Kirigami.Theme.useAlternateBackgroundColor: true

                    contentItem: ColumnLayout {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop

                            Kirigami.Icon {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium

                                visible: model?.showIcons ?? false
                                source: model?.decoration ?? ""
                            }

                            QQC2.Label {
                                id: eventLabel
                                Layout.fillWidth: true
                                text: eventDelegate.text
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                id: defaultIndicator
                                radius: width * 0.5
                                implicitWidth: Kirigami.Units.largeSpacing
                                implicitHeight: Kirigami.Units.largeSpacing
                                Layout.rightMargin: Kirigami.Units.smallSpacing
                                visible: kcm.defaultsIndicatorsVisible
                                opacity: (model?.isDefault ?? true) ? 0 : 1
                                color: Kirigami.Theme.neutralTextColor
                            }

                            Kirigami.Icon {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                readonly property bool popupActive: model?.actions?.includes("Popup") ?? false

                                source: "dialog-information"
                                opacity: popupActive ? 1 : 0.2

                                Accessible.name: QQC2.ToolTip.text
                                Accessible.role: Accessible.StaticText

                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                QQC2.ToolTip.text: popupActive ? i18nc("@info:tooltip", "This notification will be shown as a popup") : i18nc("@info:tooltip", "This notification will not be shown as a popup")
                                QQC2.ToolTip.visible: popupHover.hovered

                                HoverHandler {
                                    id: popupHover
                                }
                            }

                            Kirigami.Icon {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                readonly property bool soundActive: model?.actions?.includes("Sound") ?? false

                                source: "audio-speakers-symbolic"
                                opacity: soundActive ? 1 : 0.2

                                Accessible.name: QQC2.ToolTip.text
                                Accessible.role: Accessible.StaticText

                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                QQC2.ToolTip.text: soundActive ? i18nc("@info:tooltip", "This notification will play a sound") : i18nc("@info:tooltip", "This notification will not play a sound")
                                QQC2.ToolTip.visible: soundHover.hovered

                                HoverHandler {
                                    id: soundHover
                                }
                            }

                            QQC2.ToolButton {
                                id: expandButton
                                Layout.alignment: Qt.AlignRight
                                display: QQC2.AbstractButton.IconOnly
                                text: eventDelegate.expanded
                                    ? i18nc("@action:button unexpands delegate", "Hide options")
                                    : i18nc("@action:button expands delegate", "Show options")
                                icon.name: eventDelegate.expanded ? "arrow-down" : "arrow-right"
                                onClicked: eventDelegate.expanded = !eventDelegate.expanded
                                QQC2.ToolTip.text: text
                                QQC2.ToolTip.visible: hovered || visualFocus
                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                Accessible.description: eventDelegate.expanded
                                    ? i18nc("@action:button unexpands delegate accesssible %1 is event name",
                                            "Hide options for %1", eventLabel.text)
                                    : i18nc("@action:button expands delegate accesssible %1 is event name",
                                            "Show options for %1", eventLabel.text)
                            }
                        }

                        ColumnLayout {
                            visible: eventDelegate.expanded

                            Layout.fillWidth: true
                            Layout.leftMargin: Kirigami.Units.largeSpacing
                            spacing: Kirigami.Units.smallSpacing

                            Kirigami.Heading {
                                Layout.fillWidth: true
                                Layout.bottomMargin: Kirigami.Units.smallSpacing
                                visible: text.length > 0
                                level: 5
                                opacity: 0.75
                                text: model?.comment ?? ""
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                            }

                            ActionCheckBox {
                                id: popupCheckBox
                                actionName: "Popup"
                                text: i18nc("option:check", "Show a message in a pop-up")
                            }

                            RowLayout {
                                id: soundRow

                                ActionCheckBox {
                                    id: soundCheckBox
                                    actionName: "Sound"
                                    text: i18nc("@option:check", "Play a sound")
                                }

                                Item {
                                    Layout.fillWidth: true
                                }

                                QQC2.Button {
                                    enabled: !!model?.sound
                                    display: QQC2.AbstractButton.IconOnly
                                    icon.name: "media-playback-start"
                                    text: i18nc("@info:tooltip", "Preview sound")

                                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    QQC2.ToolTip.text: text
                                    QQC2.ToolTip.visible: hovered || visualFocus

                                    onClicked: kcm.playSound(model.sound)
                                }
                                QQC2.TextField {
                                    enabled: soundCheckBox.checked
                                    text: model?.sound ?? ""
                                    onEditingFinished: model.sound = text

                                    // Make the TextField able to shrink, but keep its implicit width when is not needed
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: implicitWidth
                                    Layout.minimumWidth: Kirigami.Units.gridUnit * 5

                                    KCM.SettingHighlighter {
                                        highlight: model?.sound !== model?.defaultSound
                                    }
                                }
                                QQC2.Button {
                                    enabled: soundCheckBox.checked && model?.sound !== model?.defaultSound
                                    display: QQC2.AbstractButton.IconOnly
                                    icon.name: "edit-reset"
                                    text: i18nc("Reset the notification sound to a default one", "Reset")

                                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    QQC2.ToolTip.text: text
                                    QQC2.ToolTip.visible: hovered || visualFocus

                                    onClicked: model.sound = model.defaultSound
                                }
                                QQC2.Button {
                                    enabled: soundCheckBox.checked
                                    display: QQC2.AbstractButton.IconOnly
                                    icon.name: "document-open-folder"
                                    text: i18nc("@action:button opens file dialog", "Choose sound file…")

                                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    QQC2.ToolTip.text: text
                                    QQC2.ToolTip.visible: hovered || visualFocus

                                    onClicked: {
                                        soundSelector.eventRow = model.index
                                        soundSelector.open()
                                    }
                                }
                            }

                            component ActionCheckBox : QQC2.CheckBox {
                                required property string actionName

                                checked: model?.actions?.includes(actionName) ?? false
                                onToggled: {
                                    const _actions = model.actions
                                    const idx = _actions.indexOf(actionName)
                                    if (checked && idx === -1 ) {
                                        _actions.push(actionName)
                                    } else if (!checked && idx > -1) {
                                        _actions.splice(idx, 1) // remove actionName
                                    } else {
                                        return // no changes needed
                                    }
                                    model.actions = _actions.sort() // Sort to make the list independent of the selection order
                                }

                                KCM.SettingHighlighter {
                                    highlight: checked !== model?.defaultActions?.includes(actionName)
                                }
                            }
                        }
                    }

                    TapHandler {
                        onTapped: {
                            eventsList.currentIndex = model.index;
                            forceActiveFocus();
                            eventDelegate.expanded = true;
                        }
                    }

                    Behavior on height {
                        NumberAnimation {
                            properties: "height"
                            duration: Kirigami.Units.shortDuration
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: soundSelector

        property var eventRow

        currentFolder: kcm.soundsLocation()
        nameFilters: ["Sound files(*.ogg *.oga *.wav)"]

        onAccepted: {
            kcm.sourcesModel.setData(kcm.sourcesModel.index(eventRow, 0, eventsModel.rootIndex), selectedFile, Private.SourcesModel.SoundRole)
        }
    }
}
