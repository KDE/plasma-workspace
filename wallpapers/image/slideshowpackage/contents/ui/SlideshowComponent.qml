/*
    SPDX-FileCopyrightText: 2013 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2014 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2019 David Redondo <kde@david-redondo.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kcmutils as KCM
import org.kde.kirigami as Kirigami
import org.kde.plasma.wallpapers.image as PlasmaWallpaper

/**
 * For proper alignment, an ancestor **MUST** have id "appearanceRoot" and property "parentLayout"
 */
ColumnLayout {
    id: slideshowComponent
    property var configuration: wallpaper.configuration
    property var screenSize: Qt.size(Screen.width, Screen.height)

    spacing: 0

    RowLayout {

        spacing: 0

        ColumnLayout {
            spacing: 0
            Layout.maximumWidth: Kirigami.Units.gridUnit * 16

            Kirigami.Separator {
                Layout.fillWidth: true
            }
            QQC2.ScrollView {
                id: foldersScroll
                Layout.fillWidth: true
                Layout.fillHeight: true

                background: Rectangle {
                    Kirigami.Theme.inherit: false
                    Kirigami.Theme.colorSet: Kirigami.Theme.View
                    color: Kirigami.Theme.backgroundColor
                }

                ListView {
                    id: slidePathsView
                    headerPositioning: ListView.OverlayHeader
                    header: Kirigami.InlineViewHeader {
                        width: slidePathsView.width
                        text: i18nd("plasma_wallpaper_org.kde.image", "Folders")
                        actions: [
                            Kirigami.Action {
                                icon.name: "list-add-symbolic"
                                text: i18ndc("plasma_wallpaper_org.kde.image", "@action button the thing being added is a folder", "Add…")
                                Accessible.name: i18ndc("plasma_wallpaper_org.kde.image", "@action:button", "Add Folder…")
                                onTriggered: root.openChooserDialog()
                            }
                        ]
                    }
                    model: imageWallpaper.slidePaths
                    delegate: Kirigami.SubtitleDelegate {
                        id: baseListItem

                        required property var modelData

                        width: slidePathsView.width
                        // Don't need a highlight or hover effects
                        hoverEnabled: false
                        down: false

                        text: {
                            var strippedPath = baseListItem.modelData.replace(/\/+$/, "");
                            return strippedPath.split('/').pop()
                        }
                        // Subtitle: the path to the folder
                        subtitle: {
                            var strippedPath = baseListItem.modelData.replace(/\/+$/, "");
                            return strippedPath.replace(/\/[^\/]*$/, '');;
                        }

                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing

                            Kirigami.TitleSubtitle {
                                Layout.fillWidth: true
                                // Header: the folder
                                title: baseListItem.text
                                subtitle: baseListItem.subtitle
                            }

                            QQC2.ToolButton {
                                icon.name: "edit-delete-remove-symbolic"
                                text: i18nd("plasma_wallpaper_org.kde.image", "Remove Folder")
                                display: QQC2.Button.IconOnly
                                onClicked: imageWallpaper.removeSlidePath(baseListItem.modelData)

                                QQC2.ToolTip.visible: hovered || visualFocus
                                QQC2.ToolTip.text: text
                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                            }

                            QQC2.ToolButton {
                                icon.name: "document-open-folder"
                                text: i18nd("plasma_wallpaper_org.kde.image", "Open Folder…")
                                display: QQC2.Button.IconOnly
                                onClicked: Qt.openUrlExternally(baseListItem.modelData)

                                QQC2.ToolTip.visible: hovered || visualFocus
                                QQC2.ToolTip.text: text
                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                            }
                        }
                    }

                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: parent.width - (Kirigami.Units.largeSpacing * 4)
                        visible: slidePathsView.count === 0
                        text: i18nd("plasma_wallpaper_org.kde.image", "There are no wallpaper locations configured")
                    }
                }
            }
        }

        Kirigami.Separator {
            Layout.fillHeight: true
        }

        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Component.onCompleted: () => {
                this.setSource("ThumbnailsComponent.qml", {"screenSize": slideshowComponent.screenSize});
            }
        }
    }
}
