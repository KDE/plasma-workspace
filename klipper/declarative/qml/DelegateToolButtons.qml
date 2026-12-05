/*
    SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2014 Sebastian Kügler <sebas@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents3

GridLayout {
    id: toolButtonsLayout

    enum ButtonRole {
        ToggleStar,
        InvokeAction,
        ShowQRCode,
        Edit,
        Remove
    }

    required property ClipboardItemDelegate clipboardItem
    required property bool shouldUseOverflowButton

    // Constants for item types (from HistoryItemType enum in historyitem.h)
    readonly property int textItemType: 2  // HistoryItemType::Text = 1 << 1

    readonly property list<var> buttonDefinitions: [
        {
            role: DelegateToolButtons.ButtonRole.InvokeAction,
            icon: "system-run",
            text: i18nd("klipper", "Invoke action"),
            visible: clipboardItem.model?.hasAction ?? false
        },
        {
            role: DelegateToolButtons.ButtonRole.ShowQRCode,
            icon: "view-barcode-qr",
            text: i18nd("klipper", "Show QR code"),
            visible: clipboardItem.type === toolButtonsLayout.textItemType
        },
        {
            role: DelegateToolButtons.ButtonRole.Edit,
            icon: "document-edit",
            text: i18nd("klipper", "Edit contents"),
            visible: clipboardItem.type === toolButtonsLayout.textItemType
        },
        {
            role: DelegateToolButtons.ButtonRole.Remove,
            icon: "edit-delete",
            text: i18nd("klipper", "Remove from history")
        },
        {
            role: DelegateToolButtons.ButtonRole.ToggleStar,
            icon: (clipboardItem.model?.starred ?? false) ? "starred-symbolic" : "non-starred-symbolic",
            text: (clipboardItem.model?.starred ?? false) ? i18nd("klipper", "Remove Star") : i18nd("klipper", "Star"),
            enabled: !!clipboardItem.model
        }
    ]

    readonly property int visibleButtonCount: {
        let count = 0;
        for (let i = 0; i < buttonDefinitions.length; i++) {
            if (buttonDefinitions[i].visible ?? true) {
                count++;
            }
        }
        return count;
    }

    readonly property Item defaultButton: visibleChildren.length > 0 ? visibleChildren[0] : this
    // https://bugreports.qt.io/browse/QTBUG-108821
    readonly property bool hovered: visibleChildren.filter(x => x.hovered).length > 0

    rows: shouldUseOverflowButton ? visibleButtonCount : 1
    columns: shouldUseOverflowButton ? 1 : visibleButtonCount
    rowSpacing: Kirigami.Units.smallSpacing
    columnSpacing: Kirigami.Units.smallSpacing

    function trigger(actionRole: int): void {
        switch (actionRole) {
        case DelegateToolButtons.ButtonRole.ToggleStar:
            if (clipboardItem.model) {
                // Make sure highlight does not jump where pointer is when using a keyboard
                clipboardItem.ListView.view.clipboardMenu.hoverBlocker.reset();
                clipboardItem.ListView.view.clipboardMenu.keyboardActivated = true;
                clipboardItem.model.starred = !(clipboardItem.model?.starred ?? false);
            }
            break;
        case DelegateToolButtons.ButtonRole.InvokeAction:
            clipboardItem.triggerAction();
            break;
        case DelegateToolButtons.ButtonRole.ShowQRCode:
            clipboardItem.barcode();
            break;
        case DelegateToolButtons.ButtonRole.Edit:
            clipboardItem.edit();
            break;
        case DelegateToolButtons.ButtonRole.Remove:
            clipboardItem.remove();
            break;
        }
    }

    Repeater {
        id: repeater
        model: toolButtonsLayout.buttonDefinitions

        PlasmaComponents3.ToolButton {
            required property int index
            required property var modelData

            Layout.fillWidth: toolButtonsLayout.shouldUseOverflowButton
            Layout.leftMargin: toolButtonsLayout.shouldUseOverflowButton ? Kirigami.Units.gridUnit : 0
            Layout.rightMargin: toolButtonsLayout.shouldUseOverflowButton ? Kirigami.Units.gridUnit : 0

            display: toolButtonsLayout.shouldUseOverflowButton ? PlasmaComponents3.AbstractButton.TextBesideIcon : PlasmaComponents3.AbstractButton.IconOnly
            text: modelData.text
            icon.name: modelData.icon
            enabled: modelData.enabled ?? true
            visible: modelData.visible ?? true

            KeyNavigation.right: (index === repeater.count - 1 ? toolButtonsLayout.clipboardItem.ListView.view : repeater.itemAt(index + 1))
            KeyNavigation.left: (index === 0 ? toolButtonsLayout.clipboardItem : repeater.itemAt(index - 1))
            PlasmaComponents3.ToolTip.text: text
            PlasmaComponents3.ToolTip.delay: Kirigami.Units.toolTipDelay
            PlasmaComponents3.ToolTip.visible: hovered || (visualFocus && (focusReason === Qt.TabFocusReason || focusReason === Qt.BacktabFocusReason))
            onClicked: toolButtonsLayout.trigger(modelData.role)
        }
    }
}
