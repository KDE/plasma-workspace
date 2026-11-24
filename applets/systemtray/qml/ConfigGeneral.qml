/*
    SPDX-FileCopyrightText: 2013 Sebastian Kügler <sebas@kde.org>
    SPDX-FileCopyrightText: 2014 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2019-2020 Konrad Materka <materka@gmail.com>
    SPDX-FileCopyrightText: 2022 ivan (@ratijas) tkachenko <me@ratijas.tk>
    SPDX-FileCopyrightText: 2025 Kristen McWilliam <kristen@kde.org>
    SPDX-FileCopyrightText: 2025 Nate Graham <nate@kde.org>
    SPDX-FileCopyrightText: 2026 Nathaniel Krebs <areyoufeelingitnowmrkrebs@gmail.com>
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kcmutils as KCMUtils
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQC
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.systemtray as SystemTray
import org.kde.plasma.plasmoid

KCMUtils.ScrollViewKCM {
    id: iconsPage

    signal configurationChanged
    property bool unsavedChanges: !(changedVisibility.size === 0 && changedShortcuts.size === 0)

    property bool cfg_scaleIconsToFit
    property int cfg_iconSize
    property int cfg_iconSpacing
    property bool cfg_reverseIconOrder
    property bool cfg_showAllItems
    property list<string> cfg_shownItems: []
    property list<string> cfg_hiddenItems: []
    property list<string> cfg_extraItems: []
    property list<string> cfg_disabledStatusNotifiers: []
    // The dialog loads and saves the draft order through this alias.
    property alias cfg_iconOrder: configModel.order
    property bool cfg_manualIconOrder

    // We can share one combobox model across all delegates, they all have the same options
    readonly property var comboBoxModel: {
        const autoElement = {
            "value": "auto",
            "text": i18nc("@item:inlistbox Show this System Tray item when relevant", "Show when relevant")
        };
        const shownElement = {
            "value": "shown",
            "text": i18nc("@item:inlistbox Always show this System Tray item", "Always show")
        };
        const hiddenElement = {
            "value": "hidden",
            "text": i18nc("@item:inlistbox Show this System Tray item only in the expanded popup", "Show only in popup")
        };
        const disabledElement = {
            "value": "disabled",
            "text": i18nc("@item:inlistbox Never show this System Tray item; disable it", "Never show (disabled)")
        };

        return cfg_showAllItems ? [autoElement, disabledElement] : [autoElement, shownElement, hiddenElement, disabledElement];
    }

    readonly property var changedShortcuts: new Map()
    readonly property var changedVisibility: new Map()

    readonly property bool isGroupedByCategory: !cfg_manualIconOrder

    QQC2.ActionGroup {
        id: entryOrderGroup
    }

    function saveConfig() {
        for (const [key, value] of changedVisibility.entries()) {
            updateVisibility(key, value);
        }
        for (const [key, value] of changedShortcuts.entries()) {
            key.globalShortcut = value;
        }
        changedShortcuts.clear();
        changedVisibility.clear();
        cfg_shownItemsChanged();
        cfg_hiddenItemsChanged();
        cfg_extraItemsChanged();
        cfg_disabledStatusNotifiersChanged();
        changedShortcutsChanged();
        changedVisibilityChanged();
    }

    function updateVisibility(itemId: string, visibility: string): void {
        const shownIndex = cfg_shownItems.indexOf(itemId);
        const hiddenIndex = cfg_hiddenItems.indexOf(itemId);
        const extraIndex = cfg_extraItems.indexOf(itemId);
        const disabledSniIndex = cfg_disabledStatusNotifiers.indexOf(itemId);

        if (shownIndex > -1) {
            cfg_shownItems.splice(shownIndex, 1);
        }
        if (hiddenIndex > -1) {
            cfg_hiddenItems.splice(hiddenIndex, 1);
        }
        if (extraIndex > -1) {
            cfg_extraItems.splice(extraIndex, 1);
        }
        if (disabledSniIndex > -1) {
            cfg_disabledStatusNotifiers.splice(disabledSniIndex, 1);
        }

        switch (visibility) {
        case "auto":
        case "auto-sni":
            cfg_extraItems.push(itemId);
            break;
        case "shown":
            cfg_extraItems.push(itemId);
        /* fallthrough*/
        case "shown-sni":
            cfg_shownItems.push(itemId);
            break;
        case "hidden":
            cfg_extraItems.push(itemId);
        /* fallthrough */
        case "hidden-sni":
            cfg_hiddenItems.push(itemId);
            break;
        case "disabled-sni":
            cfg_disabledStatusNotifiers.push(itemId);
            break;
        }
    }

    function categoryName(category) {
        switch (category) {
        case "ApplicationStatus":
            return i18nc("@title:group section title", "Application Status");
        case "Communications":
            return i18nc("@title:group section title", "Communications");
        case "SystemServices":
            return i18nc("@title:group section title", "System Services");
        case "Hardware":
            return i18nc("@title:group section title", "Hardware Control");
        case "UnknownCategory":
        default:
            return i18nc("@title:group section title", "Miscellaneous");
        }
    }

    Connections {
        target: Plasmoid.systemTrayModel
        function onRowsRemoved() {
            // if the user closes an app with a SNI that has a visibility change queued, we need to remove it
            // from the queue as the change is no longer visible in the UI.
            let idsToRemove = [...iconsPage.changedVisibility.keys()];
            for (let i = 0; i < Plasmoid.systemTrayModel.rowCount() && idsToRemove.length > 0; ++i) {
                let itemId = Plasmoid.systemTrayModel.index(i, 0).data(Qt.UserRole + 2);
                idsToRemove = idsToRemove.filter(id => id !== itemId);
            }
            idsToRemove.forEach(id => {
                iconsPage.changedVisibility.delete(id);
            });
            if (idsToRemove.length > 0) {
                iconsPage.changedVisibilityChanged();
            }
        }
    }

    header: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Kirigami.InlineMessage {
            id: disablingSniMessage
            property string appName

            function showWithAppName(appName: string) {
                disablingSniMessage.appName = appName;
                visible = true;
            }

            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            text: xi18nc("@info:usagetip", "Look for a setting in <application>%1</application> to disable its tray icon before doing it here. Some apps’ tray icons were not designed to be disabled, and using this setting may cause them to behave unexpectedly.<nl/><nl/>Use this setting at your own risk, and do not report issues to KDE or the app’s author.", appName)
            actions: [
                Kirigami.Action {
                    text: i18nc("@action:button", "I understand the risks")
                    onTriggered: disablingSniMessage.visible = false
                }
            ]
        }

        Kirigami.InlineMessage {
            id: disablingKlipperMessage

            visible: iconsPage.changedVisibility.get("org.kde.plasma.clipboard") === "disabled"
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            text: xi18nc("@info:usagetip", "Disabling the clipboard is not recommended, as it will cause copied data to be lost when the application it was copied from is closed.<nl/><nl/>Only do this if you’ve manually added a standalone Clipboard widget somewhere else, or are using a 3rd-party clipboard manager. Also, instead consider configuring the clipboard to not save history, or to only remember one item at a time.")
        }

        Kirigami.InlineMessage {
            id: disablingNotificationsMessage

            visible: iconsPage.changedVisibility.get("org.kde.plasma.notifications") === "disabled"
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            text: xi18nc("@info:usagetip", "Disabling the Notifications widget is not recommended, as notifications sent by apps will no longer be shown.<nl/><nl/>Only do this if you’ve manually added a standalone Notifications widget somewhere else, or are intentionally using a 3rd-party notification manager to handle notifications.")
        }

        Kirigami.Form {
            id: formLayout

            readonly property int maxComboboxWidth: Math.max(sizeChooser.implicitWidth, spacingChooser.implicitWidth, layoutChooser.implicitWidth)

            Layout.fillWidth: true
            Kirigami.FormGroup {
                Kirigami.FormEntry {
                    contentItem: QQC2.ComboBox {
                        id: sizeChooser

                        readonly property string scaleString: Plasmoid.formFactor === PlasmaCore.Types.Horizontal
                        ? i18nc("@item:inlistbox Icon size", "Scale with Panel height")
                        : i18nc("@item:inlistbox Icon size", "Scale with Panel width")

                        Kirigami.FormData.label: i18nc("@label:listbox Whether the system tray icons in the Panel always stay small or scale with the Panel's size", "Panel icon size:")
                        Layout.preferredWidth: formLayout.maxComboboxWidth
                        model: [
                            {
                                "label": scaleString,
                                "size": "scale"
                            },
                            {
                                "label": i18nc("@item:inlistbox Icon size", "Small"),
                                "size": "smallMedium"
                            },
                            {
                                "label": i18nc("@item:inlistbox Icon size", "Tiny"),
                                "size": "small"
                            }
                        ]
                        textRole: "label"

                        currentIndex: {
                            if (iconsPage.cfg_scaleIconsToFit) {
                                return 0;
                            } else {
                                switch (iconsPage.cfg_iconSize) {
                                    case 0: return 2; // Small
                                    case 1: return 1; // SmallMedium
                                }
                            }
                        }

                        onActivated: index => {
                            switch (model[currentIndex]["size"]) {
                                case "scale":
                                    iconsPage.cfg_scaleIconsToFit = true;
                                    iconsPage.cfg_iconSize = 1; // Reset to default when scaling is enabled
                                    break;
                                case "smallMedium":
                                    iconsPage.cfg_scaleIconsToFit = false;
                                    iconsPage.cfg_iconSize = 1;
                                    break;
                                case "small":
                                    iconsPage.cfg_scaleIconsToFit = false;
                                    iconsPage.cfg_iconSize = 0;
                                    break;
                            }
                        }
                    }
                }
                Kirigami.FormEntry {
                    contentItem: QQC2.ComboBox {
                        id: spacingChooser

                        Kirigami.FormData.label: i18nc("@label:listbox The spacing between system tray icons in the Panel", "Spacing:")
                        Layout.preferredWidth: formLayout.maxComboboxWidth
                        model: [
                            {
                                "label": i18nc("@item:inlistbox Icon spacing", "Small"),
                                "spacing": 1
                            },
                            {
                                "label": i18nc("@item:inlistbox Icon spacing", "Normal"),
                                "spacing": 2
                            },
                            {
                                "label": i18nc("@item:inlistbox Icon spacing", "Large"),
                                "spacing": 6
                            }
                        ]
                        textRole: "label"

                        currentIndex: switch (iconsPage.cfg_iconSpacing) {
                                case 1: return 0; // Small
                                case 2: return 1; // Normal
                                case 6: return 2; // Large
                        }

                        onActivated: index => {
                            iconsPage.cfg_iconSpacing = model[currentIndex]["spacing"];
                        }
                    }
                }
                Kirigami.FormEntry {
                    contentItem: QQC2.ComboBox {
                        id: layoutChooser

                        Kirigami.FormData.label: i18nc("@label:listbox Which direction system tray icons in the Panel emerge from the expander arrow", "Direction:")
                        Layout.preferredWidth: formLayout.maxComboboxWidth

                        textRole: "text"
                        valueRole: "value"

                        // Evaluate current system state for dynamic labels
                        readonly property bool isRtl: Qt.application.layoutDirection === Qt.RightToLeft
                        readonly property bool isVertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical

                        model: {
                            if (isVertical) {
                                // Vertical default is arrow at bottom, expanding upwards
                                return [
                                    { "text": i18nc("@option:inlistbox tray orientation", "Bottom-to-top"), "value": false },
                                    { "text": i18nc("@option:inlistbox tray orientation", "Top-to-bottom"), "value": true }
                                ];
                            } else if (isRtl) {
                                // RTL default is arrow on left, expanding to the right
                                return [
                                    { "text": i18nc("@option:inlistbox tray orientation", "Left-to-right"), "value": false },
                                    { "text": i18nc("@option:inlistbox tray orientation", "Right-to-left"), "value": true }
                                ];
                            } else {
                                // Standard LTR default is arrow on right, expanding to the left
                                return [
                                    { "text": i18nc("@option:inlistbox tray orientation", "Right-to-left"), "value": false },
                                    { "text": i18nc("@option:inlistbox tray orientation", "Left-to-right"), "value": true }
                                ];
                            }
                        }

                        currentIndex: iconsPage.cfg_reverseIconOrder ? 1 : 0
                        onActivated: iconsPage.cfg_reverseIconOrder = currentValue;
                    }
                    subtitle: Kirigami.Settings.tabletMode ? i18nc("@info:usagetip under a combobox when Touch Mode is on", "Automatically set to Large when in Touch Mode") : ""
                }
            }
        }
    }

    view: ListView {
        id: itemsList

        property real keySequenceColumnWidth: Kirigami.Units.gridUnit
        readonly property int iconSize: Kirigami.Units.iconSizes.smallMedium

        clip: true

        model: SystemTray.SystemTrayConfigModel {
            id: configModel
            sourceModel: Plasmoid.systemTraySourceModel
            groupedByCategory: iconsPage.isGroupedByCategory
            onRowsMoved: Qt.callLater(itemsList.restackDelegates)
        }
        currentIndex: -1
        // ListView would handle Up/Down itself and take focus away from the drag handle
        keyNavigationEnabled: false

        headerPositioning: ListView.OverlayHeader
        header: Kirigami.InlineViewHeader {
            width: itemsList.width
            text: i18nc("@title:column", "Entries")
            actions: [
                Kirigami.Action {
                    id: showAllCheckBox
                    checkable: true
                    text: i18nc("@option:check, This is referring to system tray entries", "Always show all")
                    onToggled: iconsPage.cfg_showAllItems = checked
                    checked: iconsPage.cfg_showAllItems
                    displayComponent: QQC2.CheckBox {
                        horizontalPadding: Kirigami.Units.largeSpacing
                        text: showAllCheckBox.text
                        checked: showAllCheckBox.checked
                        onToggled: showAllCheckBox.toggle()
                    }
                },
                Kirigami.Action {
                    icon.name: "search"
                    text: i18nc("@action:button", "Search")
                    displayHint: Kirigami.DisplayHint.KeepVisible
                    displayComponent: Kirigami.SearchField {
                        Component.onCompleted: {
                            if (!Kirigami.InputMethod.willShowOnActive) {
                                forceActiveFocus();
                            }
                        }
                        onTextChanged: configModel.filterText = text
                    }
                },
                Kirigami.Action {
                    text: i18nc("@title:menu Submenu for choosing how System Tray icons are ordered", "Icon order")
                    displayComponent: QQC2.ComboBox {
                        model: [groupedAction.text, manualOrderAction.text]

                        implicitContentWidthPolicy: QQC2.ComboBox.WidestText

                        currentIndex: iconsPage.isGroupedByCategory ? 0 : 1

                        onActivated: index => iconsPage.cfg_manualIconOrder = index === 1
                    }

                    Kirigami.Action {
                        id: groupedAction
                        QQC2.ActionGroup.group: entryOrderGroup
                        checkable: true
                        checked: iconsPage.isGroupedByCategory
                        text: i18nc("@item:inlistbox Icons are grouped by category and sorted alphabetically within each category", "Alphabetical by category")
                        onTriggered: iconsPage.cfg_manualIconOrder = false
                    }
                    Kirigami.Action {
                        id: manualOrderAction
                        QQC2.ActionGroup.group: entryOrderGroup
                        checkable: true
                        checked: !iconsPage.isGroupedByCategory
                        text: i18nc("@item:inlistbox Icons are freely reordered by the user", "Custom order")
                        onTriggered: iconsPage.cfg_manualIconOrder = true
                    }
                },
                Kirigami.Action {
                    enabled: !iconsPage.isGroupedByCategory && iconsPage.cfg_iconOrder.length > 0
                    icon.name: "edit-clear-all-symbolic"
                    text: i18nc("@action:button Clear the user-defined order of System Tray icons", "Clear custom order")
                    onTriggered: iconsPage.cfg_iconOrder = []
                }
            ]
        }

        function restackDelegates(): void {
            const delegates = contentItem.children.filter(item => item.itemId !== undefined).sort((a, b) => a.index - b.index);
            for (let i = 1; i < delegates.length; ++i) {
                Plasmoid.stackItemAfter(delegates[i], delegates[i - 1]);
            }
        }

        move: Transition {
            NumberAnimation {
                property: "y"
                duration: Kirigami.Units.shortDuration
                easing.type: Easing.InOutCubic
            }
        }
        moveDisplaced: Transition {
            NumberAnimation {
                property: "y"
                duration: Kirigami.Units.shortDuration
                easing.type: Easing.InOutCubic
            }
        }

        section {
            property: iconsPage.isGroupedByCategory ? "category" : ""
            delegate: Kirigami.ListSectionHeader {
                required property string section

                text: iconsPage.categoryName(section)
                width: itemsList.width
            }
        }

        delegate: Item {
            id: delegateRoot

            required property int index
            required property var applet
            required property var decoration
            required property string displayText
            required property string itemId
            required property string itemType

            width: itemsList.width
            implicitHeight: trayItemDelegate.implicitHeight

            // Tab order follows the stacking order, and delegates are created out of order (scrolling, model changes)
            Component.onCompleted: Qt.callLater(itemsList.restackDelegates)

            TrayItemDelegate {
                id: trayItemDelegate
                applet: delegateRoot.applet
                decoration: delegateRoot.decoration
                displayText: delegateRoot.displayText
                index: delegateRoot.index
                itemId: delegateRoot.itemId
                itemType: delegateRoot.itemType
            }
        }
    }

    // Re-add separator line between footer and list view
    extraFooterTopPadding: true

    /*!
    * Delegate representing each system tray item.
    */
    component TrayItemDelegate: QQC2.ItemDelegate {
        id: listItem

        required property var applet
        required property var decoration
        required property string displayText
        required property int index
        required property string itemId
        required property string itemType

        width: itemsList.width

        Kirigami.Theme.useAlternateBackgroundColor: true

        // Don't need highlight, hover, or pressed effects
        highlighted: false
        hoverEnabled: false
        down: false

        readonly property bool isPlasmoid: itemType === "Plasmoid"

        contentItem: FocusScope {
            implicitHeight: entryLayout.height

            onActiveFocusChanged: if (activeFocus) {
                itemsList.positionViewAtIndex(listItem.index, ListView.Contain);
            }

            Item {
                id: dragHandleSlot

                anchors.left: parent.left
                width: dragHandle.visible ? dragHandle.implicitWidth + entryLayout.spacing : 0
                height: entryLayout.height
                clip: true

                Behavior on width {
                    NumberAnimation {
                        duration: Kirigami.Units.shortDuration
                        easing.type: Easing.InOutCubic
                    }
                }

                Kirigami.ListItemDragHandle {
                    id: dragHandle

                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    listItem: listItem
                    listView: itemsList
                    visible: configModel.filterText.length === 0 && !iconsPage.isGroupedByCategory

                    Accessible.name: i18nc("@info:whatsthis %1 is the name of the system tray entry", "Reorder %1", listItem.displayText)

                    onMoveRequested: (oldIndex, newIndex) => configModel.move(oldIndex, newIndex)
                }
            }

            RowLayout {
                id: entryLayout

                anchors.left: dragHandleSlot.right
                anchors.right: parent.right
                height: Math.max(implicitHeight, dragHandle.visible ? dragHandle.implicitHeight : 0)
                spacing: Kirigami.Units.smallSpacing

                Kirigami.Icon {
                    implicitWidth: itemsList.iconSize
                    implicitHeight: itemsList.iconSize
                    source: listItem.decoration
                    animated: false
                }

                QQC2.Label {
                    id: nameLabel
                    Layout.fillWidth: true
                    maximumLineCount: 1
                    text: listItem.displayText
                    textFormat: Text.PlainText
                    elide: Text.ElideRight

                    QQC2.ToolTip {
                        visible: listItem.hovered && nameLabel.truncated
                        text: nameLabel.text
                    }
                }

                QQC2.ComboBox {
                    id: visibilityComboBox

                    readonly property string currentVisibility: iconsPage.changedVisibility.has(listItem.itemId) ? iconsPage.changedVisibility.get(listItem.itemId).replace("-sni", "") : originalVisibility
                    readonly property string originalVisibility: {
                        if (iconsPage.cfg_showAllItems || iconsPage.cfg_shownItems.indexOf(listItem.itemId) !== -1) {
                            return "shown";
                        } else if (iconsPage.cfg_hiddenItems.indexOf(listItem.itemId) !== -1) {
                            return "hidden";
                        } else if ((listItem.isPlasmoid && iconsPage.cfg_extraItems.indexOf(listItem.itemId) === -1) || (!listItem.isPlasmoid && iconsPage.cfg_disabledStatusNotifiers.indexOf(listItem.itemId) > -1)) {
                            return "disabled";
                        } else {
                            return "auto";
                        }
                    }

                    implicitContentWidthPolicy: QQC2.ComboBox.WidestText

                    enabled: !iconsPage.cfg_showAllItems && listItem.itemId
                    textRole: "text"
                    valueRole: "value"

                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].value === currentVisibility) {
                                return i;
                            }
                        }

                        return 0;
                    }
                    model: iconsPage.comboBoxModel

                    onActivated: index => {
                        if (currentValue !== originalVisibility) {
                            if (currentValue === "disabled" && !listItem.isPlasmoid) {
                                disablingSniMessage.showWithAppName(nameLabel.text);
                            }
                            iconsPage.changedVisibility.set(listItem.itemId, currentValue + (listItem.isPlasmoid ? "" : "-sni"));
                        } else {
                            iconsPage.changedVisibility.delete(listItem.itemId);
                        }
                        iconsPage.changedVisibilityChanged();
                    }
                }

                KQC.KeySequenceItem {
                    id: keySequenceItem
                    Layout.minimumWidth: itemsList.keySequenceColumnWidth
                    Layout.preferredWidth: itemsList.keySequenceColumnWidth

                    // We want to keep the column the same size for all items,
                    // but only when not inputting a new shortcut, as the length
                    // of the shortcut may vary quite a bit while inputting. So
                    // rather than binding to widthChanged, we update the maximum
                    // column width only at specific moments: When the item is
                    // first added, or when we know the shortcut has changed and
                    // no further input happens.
                    function updateColumnWidth() {
                        itemsList.keySequenceColumnWidth = Math.max(implicitWidth, itemsList.keySequenceColumnWidth);
                    }

                    // Delay this one tick to make sure the item has finished
                    // any layout that still needs to be done.
                    Component.onCompleted: Qt.callLater(updateColumnWidth)

                    visible: listItem.isPlasmoid
                    enabled: visibilityComboBox.currentValue !== "disabled"
                    readonly property string originalKeySequence: listItem.applet ? listItem.applet.plasmoid.globalShortcut : ""
                    keySequence: iconsPage.changedShortcuts.has(listItem.applet?.plasmoid) ? iconsPage.changedShortcuts.get(listItem.applet?.plasmoid) : originalKeySequence

                    onCaptureFinished: {
                        if (listItem.applet) {
                            if (keySequence !== listItem.applet.plasmoid.globalShortcut) {
                                iconsPage.changedShortcuts.set(listItem.applet.plasmoid, keySequence.toString());
                            } else {
                                iconsPage.changedShortcuts.delete(listItem.applet.plasmoid);
                            }
                            iconsPage.changedShortcutsChanged();

                            updateColumnWidth()
                        }
                    }
                }
                // Placeholder for when KeySequenceItem is not visible
                Item {
                    Layout.minimumWidth: itemsList.keySequenceColumnWidth
                    Layout.maximumWidth: itemsList.keySequenceColumnWidth
                    visible: !keySequenceItem.visible
                }

                QQC2.Button {
                    readonly property QtObject configureAction: (listItem.applet && listItem.applet.plasmoid.internalAction("configure")) || null

                    Accessible.name: configureAction ? configureAction.text : ""
                    icon.name: "configure"
                    enabled: configureAction && configureAction.visible && configureAction.enabled
                    // Still reserve layout space, so not setting visible to false
                    opacity: enabled ? 1 : 0
                    onClicked: configureAction.trigger()

                    QQC2.ToolTip {
                        // Strip out ampersands right before non-whitespace characters, i.e.
                        // those used to determine the alt key shortcut
                        text: parent.Accessible.name.replace(/&(?=\S)/g, "")
                    }
                }
            }
        }
    }
}
