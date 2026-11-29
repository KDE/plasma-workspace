/*
    SPDX-FileCopyrightText: 2020 Mikhail Zolotukhin <zomial@protonmail.com>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/
pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs as QtDialogs
import QtQuick.Controls as QtControls
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM
import org.kde.newstuff as NewStuff

KCM.SimpleKCM {
    id: gtkStylePage
    title: i18nc("@title:window page title", "GNOME/GTK Application Style")

    header: ColumnLayout {
        Kirigami.InlineMessage {
            id: infoLabel
            Layout.fillWidth: true

            position: Kirigami.InlineMessage.Position.Header
            showCloseButton: true
            visible: false

            Connections {
                target: kcm.gtkPage
                function onShowErrorMessage(message) {
                    infoLabel.type = Kirigami.MessageType.Error;
                    infoLabel.text = message;
                    infoLabel.visible = true;
                }
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: kcm.gtkPage.gtkThemesModel.selectedThemeMissingGtkVersions.length > 0
            text: i18nc("@info %1 is a list of GTK versions",
                        "This theme does not support GTK %1. Applications built with those versions will fall back to GTK defaults.",
                        kcm.gtkPage.gtkThemesModel.selectedThemeMissingGtkVersions.join(", "))
        }
    }

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Install from File…")
            icon.name: "document-import"
            onTriggered: fileDialogLoader.active = true
        },
        NewStuff.Action {
            text: i18nc("@action:button", "Get New…")
            configFile: "gtk_themes.knsrc"
            onEntryEvent: function (entry, event) {
                if (event == NewStuff.Entry.StatusChangedEvent) {
                    kcm.load();
                }
            }
        }
    ]

    Kirigami.Form {
        Kirigami.FormGroup {
            Kirigami.FormEntry {
                title: i18nc("@label:listbox with trailing buttons", "GTK theme:")
                contentItem: RowLayout {
                    id: gtkThemeControls
                    // Styles size text and icon-only controls differently
                    readonly property real controlHeight: Math.max(gtkThemeCombo.implicitHeight, gtkRemoveButton.implicitHeight, gtkPreviewButton.implicitHeight)

                    spacing: Kirigami.Units.smallSpacing

                    QtControls.ComboBox {
                        id: gtkThemeCombo
                        Layout.preferredHeight: gtkThemeControls.controlHeight
                        model: kcm.gtkPage.gtkThemesModel
                        currentIndex: model.findThemeIndex(kcm.gtkPage.gtkThemesModel.selectedTheme)
                        onCurrentTextChanged: function() {
                            model.selectedTheme = currentText
                            gtkRemoveButton.enabled = model.selectedThemeRemovable()
                        }
                        onActivated: model.setSelectedThemeDirty()
                        textRole: "theme-name"
                        delegate: QtControls.ItemDelegate {
                            id: gtkThemeDelegate

                            required property int index
                            required property var model

                            width: parent?.width ?? 0
                            highlighted: gtkThemeCombo.highlightedIndex === index
                            text: model["theme-name"]

                            contentItem: Kirigami.TitleSubtitle {
                                title: gtkThemeDelegate.text
                                subtitle: i18nc("@item:inlistbox Supported GTK versions, %1 is a list of numbers", "GTK %1", gtkThemeDelegate.model["gtk-versions"].join(", "))
                                font: gtkThemeDelegate.font
                                selected: gtkThemeDelegate.highlighted || gtkThemeDelegate.down
                            }
                        }
                    }

                    QtControls.Button {
                        id: gtkRemoveButton
                        Layout.preferredHeight: gtkThemeControls.controlHeight
                        icon.name: "edit-delete"
                        text: i18nc("@action:button icon only remove theme", "Remove Theme")
                        display: QtControls.Button.IconOnly
                        onClicked: gtkThemeCombo.model.removeSelectedTheme()

                        QtControls.ToolTip.visible: hovered || visualFocus
                        QtControls.ToolTip.text: text
                        QtControls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }

                trailingItems: [
                    QtControls.Button {
                        id: gtkPreviewButton
                        Layout.preferredHeight: gtkThemeControls.controlHeight
                        icon.name: "preview"
                        text: i18nc("@action:button opens gtk preview window", "Preview…")
                        onClicked: kcm.gtkPage.showGtkPreview()
                        visible: kcm.gtkPage.gtkPreviewAvailable()
                        enabled: kcm.gtkPage.gtkThemesModel.selectedThemeSupportsGtk4

                        QtControls.ToolTip.visible: hovered && !enabled // no need for visualFocus
                        QtControls.ToolTip.text: i18nc("@info:tooltip for disabled preview button", "Preview supports GTK4 themes only")
                        QtControls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                ]
            }
            Kirigami.FormEntry {
                contentItem: QtControls.CheckBox {
                    Layout.alignment: Qt.AlignHCenter
                    text: i18nc("@option:check", "Apply Plasma color scheme to Adwaita applications")
                    checked: kcm.styleSettings.colorizeAdwaita
                    onToggled: kcm.styleSettings.colorizeAdwaita = checked

                    KCM.SettingStateBinding {
                        configObject: kcm.styleSettings
                        settingName: "colorizeAdwaita"
                    }
                }
            }
        }
    }

    Loader {
        id: fileDialogLoader
        active: false
        sourceComponent: QtDialogs.FileDialog {
            title: i18nc("@title:window dialog title", "Select GTK Theme Archive")
            currentFolder: StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
            nameFilters: [ i18nc("@label file type filter, don't translate extensions", "GTK Theme Archive (*.tar.xz *.tar.gz *.tar.bz2)") ]
            Component.onCompleted: open()
            onAccepted: {
                kcm.gtkPage.installGtkThemeFromFile(selectedFile)
                fileDialogLoader.active = false
            }
            onRejected: {
                fileDialogLoader.active = false
            }
        }
    }
}
