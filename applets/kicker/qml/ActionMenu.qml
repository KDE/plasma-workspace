/*
    SPDX-FileCopyrightText: 2013 Aurélien Gâteau <agateau@kde.org>
    SPDX-FileCopyrightText: 2014-2015 Eike Hein <hein@kde.org>
    SPDX-FileCopyrightText: 2021 Mikel Johnson <mikel5764@gmail.com>
    SPDX-FileCopyrightText: 2021 Noah Davis <noahadvs@gmail.com>
    SPDX-FileCopyrightText: 2024 ivan tkachenko <me@ratijas.tk>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound
pragma Singleton

import QtQuick
import QtQuick.Templates as T

import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.private.kicker as Kicker

QtObject {
    id: root

    property T.ItemDelegate parentDelegate
    property var actionList

    readonly property bool opened: menu ? (menu.status !== PlasmaExtras.Menu.Closed) : false

    readonly property PlasmaExtras.Menu menu: PlasmaExtras.Menu {
        id: menuInstance

        visualParent: root.parentDelegate
        placement: PlasmaExtras.Menu.BottomPosedLeftAlignedPopup
    }

    signal closed()

    onOpenedChanged: {
        if (!opened) {
            closed();
        }
    }

    function fillActionMenu(actionList, favoriteModel, favoriteId) {
        // Accessing actionList can be a costly operation, so we don't
        // access it until we need the menu.

        const favoriteActions = Kicker.Tools.createFavoriteActions(i18nd, favoriteModel, favoriteId);

        if (favoriteActions) {
            if (actionList && actionList.length > 0) {
                // same logic as in kickoff's openActionMenu() in
                // AbstractKickoffItemDelegate
                // Insert favoriteActions before the "Add to" actions (called
                // "addLauncherActions" by libkicker)
                const firstAddToActionIndex = actionList.findIndex((action) =>
                    ["addToDesktop", "addToTaskManager", "addToPanel"].includes(action?.actionId),
                );
                if (firstAddToActionIndex >= 0) {
                    actionList.splice(firstAddToActionIndex, 0, ...favoriteActions);
                } else {
                    // Or at the end (with a separator) if they're not found
                    actionList.push({ type: "separator" }, ...favoriteActions);
                }
            } else {
                actionList = favoriteActions;
            }
        }

        root.actionList = actionList;
    }

    function triggerAction(actionId: string, actionArgument: var): void {
        const closeImmediately = Kicker.Tools.triggerAction(
            root.parentDelegate.baseModel,
            root.parentDelegate.index,
            actionId,
            actionArgument
        )
        if (closeImmediately) {
            root.parentDelegate.interactionConcluded()
        }
    }

    readonly property list<QtObject> __data: [
        Instantiator {
            active: root.actionList !== null
            model: root.actionList
            delegate: contextMenuItemComponent
            onObjectAdded: (index, object) => menuInstance.addMenuItem(object)
            onObjectRemoved: (index, object) => menuInstance.removeMenuItem(object)
        },

        Component {
            id: subMenuComponent

            PlasmaExtras.Menu { }
        },

        Component {
            id: contextMenuItemComponent

            PlasmaExtras.MenuItem {
                id: menuItem
                required property var modelData
                readonly property PlasmaExtras.Menu subMenu: modelData.subActions
                    ? subMenuComponent.createObject(this, { visualParent: action }) as PlasmaExtras.Menu
                    : null

                text      : modelData.text ?? ""
                enabled   : modelData.type !== "title" && (modelData.enabled ?? true)
                separator : modelData.type === "separator"
                section   : modelData.type === "title"
                icon      : modelData.icon ?? null
                checkable : modelData.checkable ?? false
                checked   : modelData.checked ?? false

                readonly property Instantiator __instantiator: Instantiator {
                    active: menuItem.subMenu !== null
                    model: menuItem.modelData.subActions
                    delegate: contextMenuItemComponent
                    onObjectAdded: (index, object) => menuItem.subMenu.addMenuItem(object)
                    onObjectRemoved: (index, object) => menuItem.subMenu.removeMenuItem(object)
                }

                onClicked: {
                    root.triggerAction(modelData.actionId, modelData.actionArgument);
                }
            }
        }
    ]
}
