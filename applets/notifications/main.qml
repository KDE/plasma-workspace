/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/
pragma ComponentBehavior: Bound

import QtQuick
import QtQml

import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.kquickcontrolsaddons // For KCMShell
import org.kde.kirigami as Kirigami

import org.kde.coreaddons as KCoreAddons
import org.kde.kcmutils as KCMUtils
import org.kde.config as KConfig

import org.kde.notificationmanager as NotificationManager

import plasma.applet.org.kde.plasma.notifications as Notifications

PlasmoidItem {
    id: root

    readonly property int unreadCount: Math.min(99, historyModelInstance.unreadNotificationsCount)

    readonly property bool inhibitedOrBroken: Notifications.Globals.inhibited || !NotificationManager.Server.valid

    readonly property bool inPanel: (Plasmoid.location === PlasmaCore.Types.TopEdge
        || Plasmoid.location === PlasmaCore.Types.RightEdge
        || Plasmoid.location === PlasmaCore.Types.BottomEdge
        || Plasmoid.location === PlasmaCore.Types.LeftEdge)

    readonly property int effectiveStatus: historyModelInstance.activeJobsCount > 0
                     || historyModelInstance.unreadNotificationsCount > 0
                     || historyModelInstance.dismissedResidentNotificationsCount > 0
                     || Notifications.Globals.inhibited ? PlasmaCore.Types.ActiveStatus
                                          : PlasmaCore.Types.PassiveStatus
    onEffectiveStatusChanged: {
        if (effectiveStatus === PlasmaCore.Types.PassiveStatus) {
            // HACK System Tray only lets applets self-hide when in Active state
            // When we clear the notifications, the status is updated right away
            // as a result of model signals, and when we then try to collapse
            // the popup isn't hidden.
            Qt.callLater(function() {
                Plasmoid.status = effectiveStatus;
            });
        } else {
            Plasmoid.status = effectiveStatus;
        }
    }

    Plasmoid.status: effectiveStatus

    toolTipSubText: {
        let lines = [];

        if (jobAggregator.count > 0) {
            let description = i18np("%1 running job", "%1 running jobs", jobAggregator.count);

            if (jobAggregator.summary) {
                if (jobAggregator.percentage > 0) {
                    description = i18nc("Job title (percentage)", "%1 (%2%)", jobAggregator.summary, jobAggregator.percentage);
                } else {
                    description = jobAggregator.summary;
                }
            } else if (jobAggregator.percentage > 0) {
                description = i18np("%1 running job (%2%)", "%1 running jobs (%2%)", jobAggregator.count, jobAggregator.percentage);
            }

            lines.push(description);
        }

        if (!NotificationManager.Server.valid) {
            lines.push(i18n("Notification service not available"));
        } else {
            // Any notification that is newer than "lastRead" is "unread"
            // since it doesn't know the popup is on screen which makes the user see it
            const actualUnread = historyModelInstance.unreadNotificationsCount - Notifications.Globals.popupNotificationsModel.activeNotificationsCount;
            if (actualUnread > 0) {
                lines.push(i18np("%1 unread notification", "%1 unread notifications", actualUnread));
            }

            const dismissedResidents = historyModelInstance.dismissedResidentNotificationsCount;
            if (dismissedResidents > 0) {
                lines.push(i18np("%1 active notification", "%1 active notifications", dismissedResidents));
            }

            if (Notifications.Globals.inhibited) {
                const inhibitedUntil = notificationSettingsInstance.notificationsInhibitedUntil
                const inhibitedUntilTime = inhibitedUntil.getTime();
                const inhibitedUntilValid = !isNaN(inhibitedUntilTime);
                const dateNow = Date.now();

                // Show until time if valid but not if too far in the future
                // TODO check app inhibition, too
                if (inhibitedUntilValid && inhibitedUntilTime - dateNow > 0
                        && inhibitedUntilTime - dateNow < 100 * 24 * 60 * 60 * 1000 /* 100 days*/) {
                        lines.push(i18n("Do not disturb until %1; middle-click to exit now",
                                     KCoreAddons.Format.formatRelativeDateTime(inhibitedUntil, Locale.ShortFormat)));
                } else {
                    lines.push(i18n("Do not disturb mode active; middle-click to exit"));
                }
            } else {
                if (lines.length === 0) {
                    lines.push(i18n("No unread notifications"));
                }
                lines.push(i18n("Middle-click to enter do not disturb mode"));
            }
        }

        return lines.join("\n");
    }

    // Even though the actual icon is drawn with custom code in CompactRepresentation,
    // set the icon property here anyway because it's useful in other contexts
    Plasmoid.icon: {
        let iconName;
        if (root.inhibitedOrBroken) {
            iconName = "notifications-disabled";
        } else if (root.unreadCount > 0) {
            iconName = "notification-active";
        } else {
            iconName = "notification-inactive"
        }
        // "active jobs" state not included here since that requires custom painting,
        // and not just a simple icon

        if (inPanel) {
            return symbolicizeIconName(iconName);
        }

        return iconName;
    }

    switchWidth: Kirigami.Units.gridUnit * 14
    // This is to let the plasmoid expand in a vertical panel for a "sidebar" notification panel
    // The CompactRepresentation size is limited to not have the notification icon grow gigantic
    // but it should still switch over to full rep once there's enough width (disregarding the limited height)
    switchHeight: Plasmoid.formFactor === PlasmaCore.Types.Vertical ? 1 : Kirigami.Units.gridUnit * 10

    onExpandedChanged: expanded => {
        if (expanded) {
            Notifications.Globals.popupNotificationsModel.hideInhibitionSummary();
        } else {
            historyModelInstance.lastRead = undefined; // reset to now
            historyModelInstance.collapseAllGroups();
        }
    }

    compactRepresentation: CompactRepresentation {
        activeCount: Notifications.Globals.popupNotificationsModel.activeNotificationsCount
        unreadCount: root.unreadCount

        jobsCount: historyModelInstance.activeJobsCount
        jobsPercentage: historyModelInstance.jobsPercentage

        inhibited: root.inhibitedOrBroken
    }

    fullRepresentation: FullRepresentation {
        appletInterface: root
        notificationSettings: notificationSettingsInstance
        clearHistoryAction: clearHistory
        historyModel: historyModelInstance
    }

    NotificationManager.Settings {
        id: notificationSettingsInstance
    }

    NotificationManager.Notifications {
        id: historyModelInstance
        showExpired: true
        showDismissed: true
        showJobs: notificationSettingsInstance.jobsInNotifications
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupApplicationsFlat
        groupLimit: 2
        expandUnread: true
        ignoreBlacklistDuringInhibition: true
        blacklistedDesktopEntries: notificationSettingsInstance.historyBlacklistedApplications
        blacklistedNotifyRcNames: notificationSettingsInstance.historyBlacklistedServices
        popupBlacklistedDesktopEntries: notificationSettingsInstance.popupBlacklistedApplications
        popupBlacklistedNotifyRcNames: notificationSettingsInstance.popupBlacklistedServices
        urgencies: {
            let urgencies = NotificationManager.Notifications.CriticalUrgency
                          | NotificationManager.Notifications.NormalUrgency;
            if (notificationSettingsInstance.lowPriorityHistory) {
                urgencies |= NotificationManager.Notifications.LowUrgency;
            }
            return urgencies;
        }

        onCountChanged: {
            if (count === 0) {
                root.closePlasmoid();
            }
        }
    }

    Notifications.JobAggregator {
        id: jobAggregator
        sourceModel: NotificationManager.Notifications {
            id: jobAggregatorModel
            showExpired: historyModelInstance.showExpired
            showDismissed: historyModelInstance.showDismissed
            showJobs: historyModelInstance.showJobs
            showNotifications: false
            ignoreBlacklistDuringInhibition: historyModelInstance.ignoreBlacklistDuringInhibition
            blacklistedDesktopEntries: historyModelInstance.blacklistedDesktopEntries
            blacklistedNotifyRcNames: historyModelInstance.blacklistedNotifyRcNames
            urgencies: historyModelInstance.urgencies
        }
    }

    function closePlasmoid() {
        if (root.hideOnWindowDeactivate && !(root.width > root.switchWidth && root.height > root.switchHeight)) {
            root.expanded = false;
        }
    }

    function clearNotificationHistoryAndShowOsd() {
        if (historyModelInstance.expiredNotificationsCount > 0 || historyModelInstance.activeNotificationsCount > 0) {
            historyModelInstance.clear(NotificationManager.Notifications.ClearExpired);
            Notifications.Globals.shortcuts.showNotificationsHistoryCleaned();
        }
    }

    function action_configure() {
        KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications");
    }

    function symbolicizeIconName(iconName) {
        const symbolicSuffix = "-symbolic";
        if (iconName.endsWith(symbolicSuffix)) {
            return iconName;
        }

        return iconName + symbolicSuffix;
    }

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            id: clearHistory
            text: i18n("Clear All Notifications")
            icon.name: "edit-clear-history"
            visible: historyModelInstance.expiredNotificationsCount > 0
            onTriggered: {
                historyModelInstance.clear(NotificationManager.Notifications.ClearExpired);
                // clear is async,
                historyModelInstance.countChanged.connect(closeWhenCleared)
            }
            function closeWhenCleared() {
                if (historyModelInstance.count === 0) {
                    root.closePlasmoid();
                }
                historyModelInstance.countChanged.disconnect(closeWhenCleared)
            }
        }
    ]

    PlasmaCore.Action {
        id: configureAction
        text: i18n("&Configure Event Notifications and Actions…")
        icon.name: "configure"
        visible: KConfig.KAuthorized.authorizeControlModule("kcm_notifications");
        onTriggered: KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications");
    }

    Component.onCompleted: {
        Notifications.Globals.adopt(root);

        // The applet's config window has nothing in it, so let's make the header's
        // "Configure" button open the KCM instead, like we do in the Bluetooth
        // and Networks applets
        Plasmoid.setInternalAction("configure", configureAction)
    }
    Component.onDestruction: {
        Notifications.Globals.forget(root);
    }

    Connections {
        target: Notifications.Globals.popupNotificationsModel

        // The user requested to show the notifications popup, probably by 
        // clicking the "Missed Notifications in Do Not Disturb" notification.
        function onShowNotificationsRequested(): void {
            if (root === Notifications.Globals.plasmoidItem) {
                root.expanded = true;
            }
        }
    }
}
