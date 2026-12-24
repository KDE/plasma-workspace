/*
    SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2024 Fushan Wen <qydwhotmail@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import QtQml.Models // DelegateChoice for Qt >= 6.9
import Qt.labs.qmlmodels // DelegateChooser

import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.components as PlasmaComponents3

import org.kde.kitemmodels as KItemModels
import org.kde.kirigami as Kirigami
import org.kde.ksvg as KSvg
import org.kde.plasma.private.clipboard as Private

PlasmaComponents3.ScrollView {
    id: clipboardMenu

    signal itemSelected(var uuid)
    signal remove(var uuid)
    signal edit(var modelData)
    signal barcode(string text)
    signal triggerAction(var uuid)
    signal configureClicked

    required property bool expanded
    required property PlasmaExtras.Representation dialogItem
    required property Private.HistoryModel model
    required property bool showsClearHistoryButton
    required property bool showsConfigureButton
    required property string barcodeType

    readonly property int pageUpPageDownSkipCount: menuListView.visibleArea.heightRatio * menuListView.count
    readonly property bool editing: T.StackView.view.currentItem instanceof EditPage

    property alias view: menuListView
    property alias hoverBlock: hoverBlock
    property bool showHeader: true
    // used to help determine whether the action buttons should show. visualFocus does not work,
    // as Qt sets OtherFocusReason even if the currentItem change was initiated by keyboard
    property bool keyboardActivated: false

    background: null
    contentWidth: availableWidth - (contentItem as ListView).leftMargin - (contentItem as ListView).rightMargin

    PlasmaComponents3.ScrollBar.horizontal.policy: PlasmaComponents3.ScrollBar.AlwaysOff

    onItemSelected: uuid => model.moveToTop(uuid);
    onRemove: uuid => {
        model.remove(uuid);
        // Prevents a race when after deleting an item, the hover would not reregister
        // and the delete button would not reappear and could not be clicked until the pointer moved again
        menuListView.forceLayout();
    }
    onEdit: modelData => {
        hoverBlock.reset();
        clipboardMenu.T.StackView.view.push(Qt.resolvedUrl("EditPage.qml"), {
            dialogItem: clipboardMenu.dialogItem,
            historyModel: clipboardMenu.model,
            uuid: modelData.uuid,
            text: modelData.display,
        });
    }
    onBarcode: text => {
        hoverBlock.reset();
        clipboardMenu.T.StackView.view.push(Qt.resolvedUrl("BarcodePage.qml"), {
            expanded: Qt.binding(() => clipboardMenu.expanded),
            stack: clipboardMenu.T.StackView.view,
            text: text,
            barcodeType: Qt.binding(() => clipboardMenu.barcodeType),
            showHeader: clipboardMenu.showHeader
        });
    }
    onTriggerAction: uuid => {
        hoverBlock.reset();
        model.invokeAction(uuid);
    }

    function sendToDevice(uuid: string, type: int, button: Item): void {
        deviceMenu.uuid = uuid;
        deviceMenu.showsSharingDevices = type !== 2; // HistoryItemType::Text
        deviceMenuModel.invalidateFilter();
        const position = button.mapToItem(clipboardMenu, 0, button.height);
        deviceMenu.popup(position.x, position.y);
    }

    onExpandedChanged: {
        hoverBlock.reset();
        if (expanded) {
            menuListView.forceActiveFocus(Qt.OtherFocusReason);
        }
    }

    Keys.forwardTo: [clipboardMenu.T.StackView.view.currentItem]
    Keys.onPressed: event => {
        if (clipboardMenu.T.StackView.view.currentItem !== clipboardMenu) {
            return;
        }

        function forwardToFilter() {
            if (filter.enabled && event.text !== "" && !filter.activeFocus) {
                if (event.matches(StandardKey.Paste)) {
                    filter.paste();
                } else {
                    filter.text += event.text;
                }
                filter.forceActiveFocus(Qt.ShortcutFocusReason);
                event.accepted = true;
            }
        }

        switch(event.key) {
        case Qt.Key_Escape: {
            if (filter.text != "") {
                filter.text = "";
                event.accepted = true;
            }
            break;
        }
        case Qt.Key_F: {
            if (event.modifiers & Qt.ControlModifier) {
                filter.forceActiveFocus(Qt.ShortcutFocusReason);
                filter.selectAll();
                event.accepted = true;
            } else {
                forwardToFilter();
            }
            break;
        }
        case Qt.Key_Tab:
        case Qt.Key_Backtab: {
            // Let natural KeyNavigation handle Tab/Backtab
            event.accepted = false;
            break;
        }
        case Qt.Key_Backspace: {
            // filter.text += event.text will break if the key is backspace
            if (!filter.activeFocus) {
                // Forward backspace to filter when not focused
                filter.forceActiveFocus(Qt.ShortcutFocusReason);
                filter.text = filter.text.slice(0, -1);
                event.accepted = true;
            } // else filter is focused, let the SearchField handle it natively
            break;
        }
        case Qt.Key_Home: {
            if (menuListView.count > 0) {
                menuListView.currentIndex = 0;
                event.accepted = true;
            }
            break;
        }
        case Qt.Key_End: {
            if (menuListView.count > 0) {
                menuListView.currentIndex = menuListView.count - 1;
                event.accepted = true;
            }
            break;
        }
        case Qt.Key_PageUp: {
            if (event.modifiers & Qt.ControlModifier && tabBar.visible) {
                // Ctrl+PgUp: Previous tab
                tabBar.setCurrentIndex(Math.max(0, tabBar.currentIndex - 1));
                event.accepted = true;
            } else if (menuListView.count > 0) {
                // Regular PgUp: Navigate list
                menuListView.currentIndex = Math.max(menuListView.currentIndex - pageUpPageDownSkipCount, 0);
                if (menuListView.currentIndex === 0) {
                    menuListView.positionViewAtBeginning();
                } else {
                    menuListView.positionViewAtIndex(menuListView.currentIndex, ListView.Beginning)
                }
                hoverBlock.reset();
                if (menuListView.currentItem) {
                    menuListView.currentItem.forceActiveFocus(Qt.BacktabFocusReason)
                }
                event.accepted = true;
            }
            break;
        }
        case Qt.Key_PageDown: {
            if (event.modifiers & Qt.ControlModifier && tabBar.visible) {
                // Ctrl+PgDn: Next tab
                tabBar.setCurrentIndex(Math.min(tabBar.count - 1, tabBar.currentIndex + 1));
                event.accepted = true;
            } else if (menuListView.count > 0) {
                // Regular PgDn: Navigate list
                menuListView.currentIndex = Math.min(menuListView.currentIndex + pageUpPageDownSkipCount, menuListView.count - 1);
                menuListView.positionViewAtIndex(menuListView.currentIndex, ListView.Beginning)
                hoverBlock.reset();
                if (menuListView.currentItem) {
                    menuListView.currentItem.forceActiveFocus(Qt.TabFocusReason)
                }
                event.accepted = true;
            }
            break;
        }
        case Qt.Key_1:
        case Qt.Key_2: {
            if (event.modifiers & Qt.AltModifier && tabBar.visible) {
                // Alt+1/Alt+2: Switch to specific tab
                const tabIndex = event.key - Qt.Key_1;
                tabBar.setCurrentIndex(tabIndex);
                event.accepted = true;
            } else {
                forwardToFilter();
            }
            break;
        }
        default: {
            // Only forward printable characters to filter
            if (event.text.length > 0 && event.text.charCodeAt(0) >= 32) {
                forwardToFilter();
            }
            break;
        }
        }
    }

    function clearFilter(): void {
        filter.clear();
    }

    function clearHistory(): void {
        clipboardMenu.model.clearHistory();
        if (!clipboardMenu.T.StackView.visible) {
            clipboardMenu.T.StackView.view.popToIndex(0);
        }
        filter.clear();
    }

    function closeBarcode(): void {
        clipboardMenu.T.StackView.view.pop()
    }

    // Hidden PlasmoidHeading for metrics purposes
    PlasmaExtras.PlasmoidHeading {
        id: metricsPlasmoidHeading
        visible: false
    }

    // Hidden metrics ToolButton for delegates to reference implicit sizing
    // Avoids creating one per delegate which would waste memory
    PlasmaComponents3.ToolButton {
        id: metricsStarButton
        visible: false
        display: PlasmaComponents3.AbstractButton.IconOnly
        icon.name: "starred-symbolic"
    }

    // Exported metrics for delegates
    readonly property int starMetricsImplicitWidth: metricsStarButton.implicitWidth
    readonly property int starMetricsImplicitHeight: metricsStarButton.implicitHeight

    property PlasmaExtras.PlasmoidHeading header: PlasmaExtras.PlasmoidHeading {
        bottomPadding: tabBar.visible ? 0 : metricsPlasmoidHeading.bottomPadding
        contentItem: ColumnLayout {
            // No extra spacing between rows; individual rows set their own spacing
            spacing: 0

            RowLayout {
                spacing: Kirigami.Units.smallSpacing
                PlasmaExtras.SearchField {
                    id: filter
                    Layout.fillWidth: true
                    enabled: menuListView.count > 0 || filter.text.length > 0
                    KeyNavigation.up: clipboardMenu.dialogItem.KeyNavigation.up /* ToolBar */
                    KeyNavigation.right: clearHistoryButton.visible ? clearHistoryButton : (tabBar.visible ? tabBar : null)
                    Keys.onDownPressed: event => {
                        if (tabBar.visible) {
                            tabBar.forceActiveFocus(Qt.TabFocusReason);
                        } else {
                            menuListView.currentIndex = 0
                            clipboardMenu.keyboardActivated = true
                            menuListView.forceActiveFocus(Qt.TabFocusReason);
                        }
                    }
                    Keys.onEnterPressed: event => Keys.returnPressed(event)
                    Keys.onReturnPressed: event => {
                        if (menuListView.currentItem !== null) {
                            menuListView.currentItem.Keys.returnPressed(event);
                        } else if (menuListView.count > 0) {
                            menuListView.itemAtIndex(0).Keys.returnPressed(event);
                        } else {
                            event.accepted = false;
                        }
                    }
                }

                PlasmaComponents3.ToolButton {
                    id: clearHistoryButton
                    visible: clipboardMenu.showsClearHistoryButton

                    icon.name: "edit-clear-history"

                    display: PlasmaComponents3.AbstractButton.IconOnly
                    text: i18nd("klipper", "Clear History")

                    KeyNavigation.left: filter
                    KeyNavigation.down: tabBar.visible ? tabBar : menuListView

                    onClicked: clipboardMenu.clearHistory()

                    PlasmaComponents3.ToolTip {
                        text: clearHistoryButton.text
                    }
                }

                PlasmaComponents3.ToolButton {
                    id: configureButton
                    visible: clipboardMenu.showsConfigureButton

                    icon.name: "configure"

                    display: PlasmaComponents3.AbstractButton.IconOnly
                    text: i18nd("klipper", "Configure Clipboard…")

                    KeyNavigation.left: clearHistoryButton
                    KeyNavigation.down: tabBar.visible ? tabBar : menuListView

                    onClicked: clipboardMenu.configureClicked()

                    PlasmaComponents3.ToolTip {
                        text: configureButton.text
                    }
                }
            }

            PlasmaComponents3.TabBar {
                id: tabBar
                Layout.fillWidth: true
                visible: clipboardMenu.model.starredCount > 0

                // TabBar focus handling
                activeFocusOnTab: true
                Keys.onUpPressed: event => filter.forceActiveFocus(Qt.BacktabFocusReason);
                Keys.onDownPressed: event => {
                    menuListView.forceActiveFocus(Qt.TabFocusReason);
                    menuListView.currentIndex = 0
                    clipboardMenu.keyboardActivated = true
                }
                Keys.onLeftPressed: event => {
                    if (tabBar.currentIndex > 0) {
                        tabBar.currentIndex--;
                    }
                }
                Keys.onRightPressed: event => {
                    if (tabBar.currentIndex < tabBar.count - 1) {
                        tabBar.currentIndex++;
                    }
                }
                Keys.onEnterPressed: event => Keys.returnPressed(event)
                Keys.onReturnPressed: event => filter.Keys.returnPressed(event) // reuse the logic from search field

                currentIndex: clipboardMenu.model.starredOnly ? 1 : 0
                onCurrentIndexChanged: {
                    clipboardMenu.model.starredOnly = (currentIndex === 1)
                    // Reset selection to first item when switching tabs
                    if (menuListView.count > 0) {
                        hoverBlock.reset();
                        menuListView.currentIndex = 0;
                        menuListView.positionViewAtBeginning();
                    }
                }

                PlasmaComponents3.TabButton {
                    text: i18nd("klipper", "All History")
                    Accessible.onPressAction: tabBar.currentIndex = PlasmaComponents3.TabBar.index
                }

                PlasmaComponents3.TabButton {
                    text: i18nd("klipper", "Starred Only")
                    Accessible.onPressAction: tabBar.currentIndex = PlasmaComponents3.TabBar.index
                }
            }
            Kirigami.InlineMessage {
                readonly property bool clipboardHasPassword: clipboardMenu.model.sourceModel.clipboardHasPassword
                readonly property bool selectionHasPassword: clipboardMenu.model.sourceModel.selectionHasPassword

                text: if (clipboardHasPassword && selectionHasPassword) {
                    i18nc("@info", "The clipboard and the selection currently hold a sensitive piece of data that will not be stored in history.")
                } else if (clipboardHasPassword) {
                    i18nc("@info", "The clipboard currently holds a sensitive piece of data that will not be stored in history.")
                } else if (selectionHasPassword) {
                    i18nc("@info", "The selection currently holds a sensitive piece of data that will not be stored in history.")
                } else {
                    ""
                }
                visible: clipboardHasPassword || selectionHasPassword
                icon.name: "preferences-security-symbolic"
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                Layout.topMargin: Kirigami.Units.smallSpacing

                actions: [
                    Kirigami.Action {
                        text: i18nc("@action:button", "Clear Secret Data")
                        icon.name: "list-remove"
                        onTriggered: clipboardMenu.model.sourceModel.clearPasswords()
                    }
                ]
            }
        }
    }

    // Stays open when the pointer leaves the item, whose tool buttons unload then.
    PlasmaComponents3.Menu {
        id: deviceMenu

        property string uuid
        // The devices that share their clipboard automatically are listed, disabled, for files and images.
        property bool showsSharingDevices: false

        parent: clipboardMenu

        Instantiator {
            model: KItemModels.KSortFilterProxyModel {
                id: deviceMenuModel
                sourceModel: Private.KdeConnectDevices
                filterRowCallback: (sourceRow, sourceParent) => deviceMenu.showsSharingDevices
                    || !sourceModel.data(sourceModel.index(sourceRow, 0, sourceParent), Private.KdeConnectDevices.SharesClipboardRole)
            }
            delegate: PlasmaComponents3.MenuItem {
                required property string name
                required property string deviceId
                required property bool paired
                required property bool reachable
                required property bool sharesClipboard

                text: {
                    if (sharesClipboard) {
                        return i18ndc("klipper", "@action:inmenu %1 is a device name, whose clipboard follows this one", "%1 (automatically shared)", name);
                    }
                    if (!paired) {
                        return i18ndc("klipper", "@action:inmenu %1 is a device name", "%1 (asks to pair)", name);
                    }
                    if (!reachable) {
                        return i18ndc("klipper", "@action:inmenu %1 is a device name", "%1 (not reachable)", name);
                    }
                    return name;
                }
                enabled: reachable && !sharesClipboard
                onTriggered: Private.KdeConnectDevices.sendItem(deviceId, deviceMenu.uuid)
            }
            onObjectAdded: (index, object) => deviceMenu.insertItem(index, object as PlasmaComponents3.MenuItem)
            onObjectRemoved: (index, object) => deviceMenu.removeItem(object as PlasmaComponents3.MenuItem)
        }
    }

    KSvg.FrameSvgItem {
        id: listItemSvg
        imagePath: "widgets/listitem"
        prefix: "normal"
        visible: false
    }

    // TODO: Deal with this magic string roleValue here, should be enum from historyitem.h
    DelegateChooser {
        id: chooser
        role: "type"
        DelegateChoice {
            roleValue: "2"
            delegate: TextItemDelegate {
                listMargins: listItemSvg.margins
                keyboardActivated: clipboardMenu.keyboardActivated
                hoverEnabled: !hoverBlock.enabled
                onHoveredChanged: if (hovered) {clipboardMenu.keyboardActivated = false}
            }
        }
        DelegateChoice {
            roleValue: "4"
            delegate: ImageItemDelegate  {
                listMargins: listItemSvg.margins
                keyboardActivated: clipboardMenu.keyboardActivated
                hoverEnabled: !hoverBlock.enabled
                onHoveredChanged: if (hovered) {clipboardMenu.keyboardActivated = false}
            }
        }
        DelegateChoice {
            roleValue: "8"
            delegate: UrlItemDelegate {
                listMargins: listItemSvg.margins
                keyboardActivated: clipboardMenu.keyboardActivated
                hoverEnabled: !hoverBlock.enabled
                onHoveredChanged: if (hovered) {clipboardMenu.keyboardActivated = false}
            }
        }
    }

    contentItem: ListView {
        id: menuListView

        readonly property alias clipboardMenu: clipboardMenu

        highlightFollowsCurrentItem: false
        currentIndex: 0

        // ListView KeyNavigation for when no items have focus
        KeyNavigation.left: tabBar.visible ? tabBar : filter

        model: KItemModels.KSortFilterProxyModel {
            sourceModel: clipboardMenu.model
            filterRoleName: "display"
            filterString: filter.text
            filterCaseSensitivity: Qt.CaseInsensitive
            onFilterStringChanged: {
                menuListView.currentIndex = 0;
                menuListView.positionViewAtBeginning();
                hoverBlock.reset();
            }
        }

        //topMargin is implemented as a header to make positionViewAtBeginnning work properly
        bottomMargin: Kirigami.Units.largeSpacing
        leftMargin: Kirigami.Units.largeSpacing
        rightMargin: Kirigami.Units.largeSpacing

        reuseItems: true

        header: Item { implicitHeight: Kirigami.Units.largeSpacing }

        delegate: chooser

        HoverBlocker {
            id: hoverBlock
            anchors.fill: parent
            z: 10
        }

        Keys.onUpPressed: event => {
            if (menuListView.currentIndex > 0) {
                menuListView.decrementCurrentIndex();
                clipboardMenu.keyboardActivated = true
                if (currentIndex === 0) {
                    menuListView.positionViewAtBeginning();
                } else {
                    menuListView.positionViewAtIndex(menuListView.currentIndex, ListView.Contain);
                }
                hoverBlock.reset();
            } else {
                // At top of list, or list is empty. Focus TabBar or filter depending on visibility.
                if (tabBar.visible) {
                    tabBar.forceActiveFocus(Qt.BacktabFocusReason);
                } else {
                    filter.forceActiveFocus(Qt.BacktabFocusReason);
                }
            }
        }

        Keys.onDownPressed: event => {
            if (menuListView.currentIndex < menuListView.count - 1) {
                menuListView.incrementCurrentIndex();
                clipboardMenu.keyboardActivated = true
                menuListView.positionViewAtIndex(menuListView.currentIndex, ListView.Contain);
                hoverBlock.reset();
            } else {
                // At bottom of list, or list is empty.
                // If list is not empty, stay here. If empty, let nav happen.
                event.accepted = menuListView.count > 0;
            }
        }

        Loader {
            id: emptyHint

            anchors.centerIn: parent
            width: parent.width - (Kirigami.Units.gridUnit * 4)

            active: menuListView.count === 0
            visible: active
            asynchronous: true

            sourceComponent: PlasmaExtras.PlaceholderMessage {
                width: parent.width
                readonly property bool hasText: filter.text.length > 0
                iconName: hasText ? "edit-none" : "edit-paste"
                text: hasText ? i18nd("klipper", "No matches") : i18nd("klipper", "Clipboard is empty")
            }
        }
    }
}
