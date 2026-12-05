/*
    SPDX-FileCopyrightText: 2013 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2014 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2019 David Redondo <kde@david-redondo.de>
    SPDX-FileCopyrightText: 2023 Méven Car <meven@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQml

import org.kde.newstuff as NewStuff
import org.kde.kirigami as Kirigami

import org.kde.kcmutils as KCM

import org.kde.plasma.kcm.wallpaper
import org.kde.plasma.configuration

// Not using AbstractKCM because we're not using any of it features, not even one
Kirigami.ScrollablePage {
    id: appearanceRoot

    title: i18nc("@title:window", "Wallpaper")

    signal configurationChanged

    property alias parentLayout: parentLayout

    readonly property bool contentReady: main.currentItem !== null

    implicitWidth: Kirigami.Units.gridUnit * 15
    implicitHeight: Kirigami.Units.gridUnit * 30

    padding: 0
    topPadding: 6 // match SimpleKCM defaults

    actions: [
        Kirigami.Action {
            id: allScreensAction
            text: i18nc("@option:check Set the wallpaper for all screens", "Set for all screens")
            visible: kcm.screens.length > 1
            checkable: true
            checked: kcm.allScreens
            onTriggered: kcm.allScreens = checked
            displayComponent: QQC2.Switch {
                text: allScreensAction.text
                checked: allScreensAction.checked
                visible: allScreensAction.visible
                onToggled: allScreensAction.trigger()
            }
        },
        Kirigami.Action {
            displayComponent: RowLayout {
                QQC2.Label {
                    id: typelabel
                    Kirigami.MnemonicData.enabled: true
                    Kirigami.MnemonicData.label: i18nc("@label:listbox Wallpaper plugin type, keep short", "Type:")
                    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.ActionElement
                    text: Kirigami.MnemonicData.richTextLabel
                }
                QQC2.ComboBox {
                    id: wallpaperComboBox

                    function selectCurrentWallpaperPlugin() {
                        currentIndex = indexOfValue(kcm.currentWallpaper)
                        activated(currentIndex)
                    }

                    Shortcut {
                        sequence: typelabel.Kirigami.MnemonicData.sequence
                        onActivated: wallpaperComboBox.forceActiveFocus(Qt.ShortcutFocusReason)
                    }

                    model: kcm.wallpaperConfigModel
                    textRole: "name"
                    valueRole: "pluginName"
                    displayText: currentText
                    flat: !wallpaperTypeHighlighter.highlight
                    // HACK: desktop-style does not give us implicitIndicatorWidth, so guess a gridUnit
                    // drop once we no longer care about desktop-style compatibility
                    implicitWidth: comboBoxTextMetrics.advanceWidth + Math.round (Math.max(implicitIndicatorWidth, Kirigami.Units.gridUnit * 1.5)) + spacing + leftPadding + rightPadding
                    onActivated: {
                        kcm.currentWallpaper = currentValue
                        // Assign sourceFile only to a useful value so StackView won't load emptyConfig on startup.
                        // An empty source means the plugin has no config page and the previous one
                        // must still go; index < 0 means the plugin isn't resolved yet and nothing
                        // should load, so that StackView stays empty on startup.
                        if (currentIndex >= 0 && kcm.configuration) {
                            main.sourceFile = kcm.wallpaperPluginSource
                        }
                    }

                    KCM.SettingHighlighter {
                        id: wallpaperTypeHighlighter
                        highlight: kcm.currentWallpaper !== "org.kde.image" && kcm.defaultsIndicatorsVisible
                    }

                    Component.onCompleted: {
                        selectCurrentWallpaperPlugin();
                    }

                    Connections {
                        enabled: true
                        target: kcm.wallpaperConfigModel
                        function onWallpaperPluginsChanged() {
                            wallpaperComboBox.selectCurrentWallpaperPlugin();
                        }
                    }

                    Connections {
                        target: kcm
                        function onSelectedScreenChanged () { wallpaperComboBox.selectCurrentWallpaperPlugin() }
                        function onCurrentWallpaperChanged () { wallpaperComboBox.selectCurrentWallpaperPlugin() }
                    }

                    TextMetrics {
                        id: comboBoxTextMetrics
                        text: wallpaperComboBox.displayText
                    }
                }

                TapHandler {
                    onPressedChanged: if (pressed) {
                        if (wallpaperComboBox.popup.opened) {
                            wallpaperComboBox.popup.close()
                        } else {
                            wallpaperComboBox.popup.open()
                        }
                    }
                }
            }
        },
        NewStuff.Action {
            configFile: "wallpaperplugin.knsrc"
            text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@action:button", "Get New Plugins…")
        }
    ]

    function onConfigurationChanged() {
        kcm.configuration.keys().forEach(key => {
            const cfgKey = "cfg_" + key;
            if (main.currentItem[cfgKey] !== undefined) {
                kcm.configuration[key] = main.currentItem[cfgKey]
            }
        })
    }

    ColumnLayout {

        // We want to hide the content until the plugin is loaded, otherwise layout will flicker for a couple of frames
        opacity: appearanceRoot.contentReady ? 1 : 0

        height: Math.max(implicitHeight, appearanceRoot.availableHeight)
        width: appearanceRoot.availableWidth

        spacing: 0

        ScreenView {
            visible: !kcm.allScreens && kcm.screens.length > 1

            Layout.fillWidth: true
            implicitHeight: Kirigami.Units.gridUnit * 10

            outputs: kcm.screens
            selectedScreen: kcm.selectedScreen

            onScreenSelected: (screenName) => { kcm.setSelectedScreen(screenName) }
        }

        Kirigami.FormLayout { // only for backward compatibility
            id: parentLayout // needed for twinFormLayouts to work in wallpaper plugins
            Layout.fillWidth: true
        }

        Item {
            id: emptyConfig
        }

        QQC2.StackView {
            id: main
            implicitHeight: main.empty ? 0 : (currentItem?.implicitHeight ?? 0)

            Layout.fillHeight: true;
            Layout.fillWidth: true;

            property string sourceFile: "tbd"

            onSourceFileChanged: loadSourceFile()

            Connections {
                target: kcm
                function onSelectedScreenChanged () { main.onScreenChanged() }

                function onConfigurationChanged() { main.onWallpaperConfigurationChanged() }
            }

            Connections {
                enabled: main.currentItem?.hasOwnProperty("saveConfig") ?? false
                target: kcm
                function onSettingsSaved() { main.currentItem.saveConfig(); }
            }

            Connections {
                enabled: main.currentItem != null
                target: main.currentItem
                function onConfigurationChanged() { kcm.needsSave = true; }
            }

            function onWallpaperConfigurationChanged() {
                let wallpaperConfig = kcm.configuration
                if (!main.currentItem) {
                    // The configuration became available before any page was loaded
                    return
                }
                wallpaperConfig.keys().forEach(key => {
                    const cfgKey = "cfg_" + key;
                    if (cfgKey in main.currentItem) {

                        let changedSignal = main.currentItem[cfgKey + "Changed"]
                        if (changedSignal) {
                            changedSignal.disconnect(appearanceRoot.onConfigurationChanged);
                        }
                        main.currentItem[cfgKey] = wallpaperConfig[key];

                        changedSignal = main.currentItem[cfgKey + "Changed"]
                        if (changedSignal) {
                            changedSignal.connect(appearanceRoot.onConfigurationChanged)
                        }
                    }
                })
            }

            function onScreenChanged() {
                if (!main.currentItem) {
                    return ;
                }
                main.currentItem.screen = kcm.selectedScreen;
            }

            function loadSourceFile() {
                const wallpaperConfig = kcm.configuration;
                const wallpaperPluginSource = main.sourceFile
                // BUG 407619: wallpaperConfig can be null before calling `ContainmentItem::loadWallpaper()`
                if (wallpaperConfig && wallpaperPluginSource) {
                    let props = {
                        "configDialog": kcm,
                        "wallpaperConfiguration": wallpaperConfig
                    };

                    // Some third-party wallpaper plugins need the config keys to be set initially.
                    // We should not break them within one Plasma major version, but setting everything
                    // will lead to an error message for every unused property (and some, like KConfigXT
                    // default values, are used by almost no plugin configuration). We load the config
                    // page in a temp variable first, then use that to figure out which ones we need to
                    // set initially.
                    // TODO Plasma 7: consider whether we can drop this workaround
                    // Hidden because destroy() only takes effect at the end of the event loop,
                    // so this second copy of the config page would be painted meanwhile.
                    const temp = Qt.createComponent(Qt.resolvedUrl(wallpaperPluginSource))
                                   .createObject(appearanceRoot, Object.assign({"visible": false}, props))
                    wallpaperConfig.keys().forEach(key => {
                        const cfgKey = "cfg_" + key;
                        if (cfgKey in temp) {
                            props[cfgKey] = wallpaperConfig[key]
                        }
                    })
                    if ("screen" in temp) {
                        props["screen"] = kcm.selectedScreen
                    }
                    temp.destroy()

                    const newItem = replace(Qt.resolvedUrl(wallpaperPluginSource), props)

                    wallpaperConfig.keys().forEach(key => {
                        const cfgKey = "cfg_" + key;
                        if (cfgKey in newItem) {
                            let changedSignal = main.currentItem[cfgKey + "Changed"]
                            if (changedSignal) {
                                changedSignal.connect(appearanceRoot.onConfigurationChanged)
                            }
                        }
                    });

                    const configurationChangedSignal = newItem.configurationChanged
                    if (configurationChangedSignal) {
                        configurationChangedSignal.connect(appearanceRoot.onConfigurationChanged)
                    }
                } else {
                    replace(emptyConfig)
                }
            }
        }
    }

}
