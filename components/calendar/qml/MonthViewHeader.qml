/*
    SPDX-FileCopyrightText: 2022 Tanbir Jishan <tantalising007@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras

// NOTE : This header is designed to be usable by both the generic calendar component and the digital clock applet
// which requires a little different layout to accommodate for configure and pin buttons because it may be in panel

//                      CALENDAR                                               DIGTAL CLOCK
// |---------------------------------------------------|  |----------------------------------------------------|
// | January                              < today >    |  | January                            config+  pin/   |
// |        Days          Months         Year          |  |   Days       Months       Year          < today >  |
// |                                                   |  |                                                    |
// |               Rest of the calendar                |  |              Rest of the calendar                  |
// |...................................................|  |....................................................|
//


Item {
    id: root

    required property T.SwipeView parentSwipeView
    // Can't use the real type due to a "Cyclic dependency"
    required property QtObject /*MonthView*/ monthViewRoot

    readonly property bool isDigitalClock: (monthViewRoot as MonthView).showDigitalClockHeader
    readonly property var buttons: isDigitalClock ? dateManipulationButtonsForDigitalClock : dateManipulationButtons
    readonly property T.AbstractButton tabButton: isDigitalClock ? configureButton : todayButton
    readonly property T.AbstractButton previousButton: buttons.previousButton
    readonly property T.AbstractButton todayButton: buttons.todayButton
    readonly property T.AbstractButton nextButton: buttons.nextButton
    readonly property alias tabBar: tabBar
    readonly property alias heading: heading
    readonly property alias configureButton: dateAndPinButtons.configureButton
    readonly property alias pinButton: dateAndPinButtons.pinButton
    // Optional secondary line below the heading, e.g. the date in an alternate calendar system
    property string subtitle

    implicitWidth: viewHeader.implicitWidth
    implicitHeight: viewHeader.implicitHeight

    KeyNavigation.up: configureButton

    Loader {
        anchors.fill: parent
        sourceComponent: PlasmaExtras.PlasmoidHeading {}
        active: root.isDigitalClock
    }

    ColumnLayout {
        id: viewHeader
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            spacing: 0
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.alignment: Qt.AlignTop

            Kirigami.Heading {
                id: heading
                // Needed for Appium testing
                objectName: "monthHeader"

                text: root.parentSwipeView.currentIndex > 0 || (root.monthViewRoot as MonthView).selectedYear !== today.getFullYear()
                    ? i18ndc("plasmashellprivateplugin", "Format: month year", "%1 %2",
                        (root.monthViewRoot as MonthView).selectedMonth, (root.monthViewRoot as MonthView).selectedYear.toString())
                    : (root.monthViewRoot as MonthView).selectedMonth
                textFormat: Text.PlainText
                level: root.isDigitalClock ? 1 : 2
                elide: Text.ElideRight
                font.capitalization: Font.Capitalize
                Layout.fillWidth: true
            }

            Loader {
                id: dateManipulationButtons

                readonly property T.AbstractButton previousButton: (item as ButtonsGroup)?.previousButton ?? null
                readonly property T.AbstractButton todayButton: (item as ButtonsGroup)?.todayButton ?? null
                readonly property T.AbstractButton nextButton: (item as ButtonsGroup)?.nextButton ?? null

                sourceComponent: buttonsGroup
                active: !root.isDigitalClock
            }

            Loader {
                id: dateAndPinButtons

                readonly property T.AbstractButton configureButton: (item as DateAndPin)?.configureButton ?? null
                readonly property T.AbstractButton pinButton: (item as DateAndPin)?.pinButton ?? null

                sourceComponent: dateAndPin
                active: root.isDigitalClock
            }
        }

        PlasmaComponents.Label {
            visible: root.subtitle.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.topMargin: -Kirigami.Units.smallSpacing

            font.pixelSize: Kirigami.Theme.smallFont.pixelSize
            text: root.subtitle
            textFormat: Text.PlainText
            elide: Text.ElideRight
        }

        RowLayout {
            spacing: 0
            Layout.alignment: Qt.AlignBottom
            PlasmaComponents.TabBar {
                id: tabBar

                // default to otherFocusReason, as arrow keys from a tab button will
                // also set that (and not show focus markers on the tab button itself).
                // This avoids the focus markers from randomly appearing and disappearing
                // while arrowing through the elements
                function focusFirstButton(focusReason=Qt.OtherFocusReason) : void {
                    currentIndex = 0
                    monthViewTabButton.forceActiveFocus(focusReason)
                }
                function focusLastButton(focusReason=Qt.OtherFocusReason) : void {
                    currentIndex = 2
                    decadeViewTabButton.forceActiveFocus(focusReason)
                }

                currentIndex: root.parentSwipeView.currentIndex
                Layout.fillWidth: true
                Layout.bottomMargin: root.isDigitalClock ? 0 : Kirigami.Units.smallSpacing

                KeyNavigation.up: root.isDigitalClock ? root.configureButton : root.previousButton
                KeyNavigation.right: dateManipulationButtonsForDigitalClock.previousButton
                KeyNavigation.left: (root.monthViewRoot as MonthView).eventButton && (root.monthViewRoot as MonthView).eventButton.visible
                    ? (root.monthViewRoot as MonthView).eventButton
                    : (root.monthViewRoot as MonthView).eventButton && (root.monthViewRoot as MonthView).eventButton.KeyNavigation.down

                onFocusChanged: {
                    if (!focus) {
                        // Rebind after potential key navigation
                        currentIndex = Qt.binding(() => root.parentSwipeView.currentIndex);
                    }
                }

                PlasmaComponents.TabButton {
                    id: monthViewTabButton
                    Accessible.onPressAction: clicked()
                    text: i18nd("plasmashellprivateplugin", "Days");
                    onClicked: (root.monthViewRoot as MonthView).showMonthView();
                    display: T.AbstractButton.TextOnly
                    Keys.onReturnPressed: animateClick()
                    Keys.onEnterPressed: animateClick()
                }
                PlasmaComponents.TabButton {
                    Accessible.onPressAction: clicked()
                    text: i18nd("plasmashellprivateplugin", "Months");
                    onClicked: (root.monthViewRoot as MonthView).showYearView();
                    display: T.AbstractButton.TextOnly
                    Keys.onReturnPressed: animateClick()
                    Keys.onEnterPressed: animateClick()
                }
                PlasmaComponents.TabButton {
                    id: decadeViewTabButton
                    Accessible.onPressAction: clicked()
                    text: i18nd("plasmashellprivateplugin", "Years");
                    onClicked: (root.monthViewRoot as MonthView).showDecadeView();
                    display: T.AbstractButton.TextOnly
                    Keys.onReturnPressed: animateClick()
                    Keys.onEnterPressed: animateClick()
                }
            }

            Loader {
                id: dateManipulationButtonsForDigitalClock

                readonly property T.AbstractButton previousButton: (item as ButtonsGroup)?.previousButton ?? null
                readonly property T.AbstractButton todayButton: (item as ButtonsGroup)?.todayButton ?? null
                readonly property T.AbstractButton nextButton: (item as ButtonsGroup)?.nextButton ?? null

                sourceComponent: buttonsGroup
                active: root.isDigitalClock
            }
        }
    }

    // ------------------------------------------ UI ends ------------------------------------------------- //

    component ButtonsGroup: RowLayout {
        spacing: 0

        readonly property alias previousButton: previousButton
        readonly property alias todayButton: todayButton
        readonly property alias nextButton: nextButton

        KeyNavigation.up: root.configureButton
        Keys.onDownPressed: (event) => {
            if (root.isDigitalClock) {
                event.accepted = false
            } else {
                tabBar.focusFirstButton()
            }
        }

        PlasmaComponents.ToolButton {
            id: previousButton
            text: {
                switch ((root.monthViewRoot as MonthView).calendarViewDisplayed) {
                    case MonthView.CalendarView.DayView:
                        return i18nd("plasmashellprivateplugin", "Previous Month")
                    case MonthView.CalendarView.MonthView:
                        return i18nd("plasmashellprivateplugin", "Previous Year")
                    case MonthView.CalendarView.YearView:
                        return i18nd("plasmashellprivateplugin", "Previous Decade")
                    default:
                        return "";
                }
            }

            icon.name: Application.layoutDirection === Qt.RightToLeft ? "go-next" : "go-previous"
            display: T.AbstractButton.IconOnly
            Keys.onLeftPressed: if (root.isDigitalClock) { tabBar.focusLastButton() }
            KeyNavigation.right: todayButton

            onClicked: (root.monthViewRoot as MonthView).previousView()
            Keys.onReturnPressed: animateClick()
            Keys.onEnterPressed: animateClick()
            PlasmaComponents.ToolTip { text: previousButton.text  }
        }

        PlasmaComponents.ToolButton {
            id: todayButton
            text: i18ndc("plasmashellprivateplugin", "Reset calendar to today", "Today")
            Accessible.description: i18nd("plasmashellprivateplugin", "Reset calendar to today")
            KeyNavigation.right: nextButton

            onClicked: (root.monthViewRoot as MonthView).resetToToday()
            Keys.onReturnPressed: animateClick()
            Keys.onEnterPressed: animateClick()
        }

        PlasmaComponents.ToolButton {
            id: nextButton
            text: {
                switch ((root.monthViewRoot as MonthView).calendarViewDisplayed) {
                    case MonthView.CalendarView.DayView:
                        return i18nd("plasmashellprivateplugin", "Next Month")
                    case MonthView.CalendarView.MonthView:
                        return i18nd("plasmashellprivateplugin", "Next Year")
                    case MonthView.CalendarView.YearView:
                        return i18nd("plasmashellprivateplugin", "Next Decade")
                    default:
                        return "";
                }
            }

            icon.name: Application.layoutDirection === Qt.RightToLeft ? "go-previous" : "go-next"
            display: T.AbstractButton.IconOnly
            KeyNavigation.tab: root.parentSwipeView

            onClicked: (root.monthViewRoot as MonthView).nextView()
            Keys.onReturnPressed: animateClick()
            Keys.onEnterPressed: animateClick()
            PlasmaComponents.ToolTip { text: nextButton.text }
        }
    }

    Component {
        id: buttonsGroup

        ButtonsGroup { }
    }

    component DateAndPin: RowLayout {
        readonly property alias configureButton: configureButton
        readonly property alias pinButton: pinButtonInstance

        KeyNavigation.up: pinButtonInstance

        PlasmaComponents.ToolButton {
            id: configureButton

            visible: (root.monthViewRoot as MonthView).digitalClock.internalAction("configure").enabled

            display: T.AbstractButton.IconOnly
            icon.name: "configure"
            text: (root.monthViewRoot as MonthView).digitalClock.internalAction("configure").text

            KeyNavigation.left: tabBar.KeyNavigation.left
            KeyNavigation.right: pinButtonInstance
            KeyNavigation.down: root.todayButton

            onClicked: (root.monthViewRoot as MonthView).digitalClock.internalAction("configure").trigger()
            Keys.onReturnPressed: animateClick()
            Keys.onEnterPressed: animateClick()
            PlasmaComponents.ToolTip {
                text: configureButton.text
            }
        }

        // Allows the user to keep the calendar open for reference
        PlasmaComponents.ToolButton {
            id: pinButtonInstance

            checkable: true
            checked: (root.monthViewRoot as MonthView).digitalClock.configuration.pin

            display: T.AbstractButton.IconOnly
            icon.name: "window-pin"
            text: i18ndc("plasmashellprivateplugin", "@info:tooltip", "Keep Open")

            KeyNavigation.down: root.nextButton

            onToggled: (root.monthViewRoot as MonthView).digitalClock.configuration.pin = checked
            Keys.onReturnPressed: animateClick()
            Keys.onEnterPressed: animateClick()

            PlasmaComponents.ToolTip.visible: hovered || visualFocus
            PlasmaComponents.ToolTip.text: text
            PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }

    Component {
        id: dateAndPin

        DateAndPin { }
    }
}
