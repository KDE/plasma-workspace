/*
    SPDX-FileCopyrightText: 2025 Méven Car <meven@kde.org>
    SPDX-FileCopyrightText: 2025 Arjen Hiemstra <ahiemstra@heimr.nl>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/
pragma ComponentBehavior: Bound

import QtQuick
import QtQml
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.coreaddons as KCoreAddons
import org.kde.notificationmanager as NotificationManager
import org.kde.plasma.components as PlasmaComponents3

import org.kde.quickcharts as Charts
import org.kde.quickcharts.controls as ChartsControls

Item {
    id: root

    property ModelInterface modelInterface
    property bool expanded

    // Whether the chart is the thing showing the speed, so that the reading is not written out a
    // second time beside it.
    readonly property bool chartVisible: chartContainer.visible

    readonly property int speed: modelInterface.jobDetails ? modelInterface.jobDetails.speed : 0
    readonly property int averageSpeed: modelInterface.jobDetails && modelInterface.jobDetails.elapsedTime > 0
        ? modelInterface.jobDetails.processedBytes / modelInterface.jobDetails.elapsedTime * 1000
        : 0

    // The job keeps the readings, so a chart opened late still has the whole job.
    readonly property var speedHistory: modelInterface.jobDetails ? modelInterface.jobDetails.speedHistory : []

    readonly property real maxSpeed: speedHistory.length > 0 ? Math.max(...speedHistory) : 0

    // Rounded up to a one, a two or a five: readings wander, and an axis following the highest of
    // them exactly redraws the whole line at a new height on every reading.
    readonly property real scaleTop: {
        const peak = root.maxSpeed * 1.05;
        if (!(peak > 0)) {
            return 1;
        }
        // Binary steps, so formatByteSize writes round labels beside them.
        const unit = Math.pow(1024, Math.floor(Math.log(peak) / Math.log(1024)));
        for (const step of [1, 2, 5, 10, 20, 50, 100, 200, 500]) {
            if (peak <= step * unit) {
                return step * unit;
            }
        }
        return 1024 * unit;
    }

    // Taken from the readings, not worked out again from the bytes: the two round differently and
    // the line swims under the edge meant to follow it.
    readonly property real reached: chartValues.length > 1
        ? (speedHistory.length - 1) / (chartValues.length - 1)
        : 0

    // Always a hundred points: the chart anti-aliases against its own diagonal, so one that grows
    // narrow when there is little to show draws that little badly. The points past where the job
    // has got repeat the last reading and are covered rather than drawn.
    readonly property var chartValues: {
        const history = root.speedHistory;
        if (history.length === 0) {
            return history;
        }
        const values = history.slice();
        const last = values[values.length - 1];
        while (values.length < 100) {
            values.push(last);
        }
        return values;
    }

    Layout.minimumHeight: chartContainer.active ? Kirigami.Units.gridUnit * 10 :
        // Even when indeterminate, we want to reserve the height for the text, otherwise it's too tightly spaced
        progressText.implicitHeight

    Layout.fillWidth: true

    PlasmaComponents3.Label {
        id: metricsLabel
        visible: false
        font: Kirigami.Theme.smallFont
        // Widest label the Y axis can realistically show, used to reserve space for the axis labels
        text: i18ndc("plasma_applet_org.kde.plasma.notifications", "Bytes per second", "%1/s", KCoreAddons.Format.formatByteSize(1000 * 1024 * 1024))
        textFormat: Text.PlainText
    }

    Loader {
        id: chartContainer

        active: root.speedHistory.length >= 2 && root.expanded
        visible: active

        anchors.fill: parent

        sourceComponent: Item {
            ChartsControls.AxisLabels {
                id: axisLabels

                anchors {
                    left: parent.left
                    top: plotArea.top
                    bottom: plotArea.bottom
                }

                width: Math.max(metricsLabel.implicitWidth, axisLabels.implicitWidth)
                alignment: Qt.AlignLeft | Qt.AlignVCenter
                constrainToBounds: false
                direction: ChartsControls.AxisLabels.VerticalBottomTop

                delegate: PlasmaComponents3.Label {
                    text:  i18ndc("plasma_applet_org.kde.plasma.notifications", "Bytes per second", "%1/s", KCoreAddons.Format.formatByteSize(ChartsControls.AxisLabels.label))
                    font: Kirigami.Theme.smallFont
                    textFormat: Text.PlainText
                }

                source: Charts.ChartAxisSource {
                    chart: lineChart
                    axis: Charts.ChartAxisSource.YAxis
                    itemCount: 5
                }
            }

            Item {
                id: plotArea

                anchors {
                    left: axisLabels.right
                    leftMargin: Kirigami.Units.smallSpacing
                    right: parent.right
                    top: parent.top
                    topMargin: Math.round(metricsLabel.implicitHeight / 2) + Kirigami.Units.smallSpacing
                    bottom: legend.top
                    bottomMargin: Math.round(metricsLabel.implicitHeight / 2) + Kirigami.Units.smallSpacing
                }
            }

            ChartsControls.GridLines {
                anchors.fill: plotArea
                direction: ChartsControls.GridLines.Vertical
                minor.visible: false
                major.count: 3
                major.lineWidth: 1
                // Same calculation as Kirigami Separator
                major.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.4)
            }

            Item {
                id: reached

                anchors {
                    left: plotArea.left
                    top: plotArea.top
                    bottom: plotArea.bottom
                }
                width: plotArea.width * root.reached
                clip: true

                Charts.LineChart {
                    id: lineChart

                    anchors {
                        left: parent.left
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: plotArea.width

                    xRange.from: 0
                    // The range is the count, not the last index: the chart draws that many points
                    // and spaces them by width/(count - 1), so a range short by one drops the last
                    // reading and spreads the rest wider than the window expects.
                    xRange.to: Math.max(2, root.chartValues.length)
                    xRange.automatic: false

                    yRange.from: 0
                    yRange.to: root.scaleTop
                    yRange.automatic: false

                    lineWidth: 1
                    interpolate: true

                    valueSources: Charts.ArraySource {
                        array: root.chartValues
                    }

                    nameSource: Charts.SingleValueSource {
                        value: i18nd("plasma_applet_org.kde.plasma.notifications", "Speed")
                    }

                    colorSource: Charts.SingleValueSource {
                        value: Kirigami.Theme.highlightColor
                    }

                    fillColorSource: Charts.SingleValueSource {
                        value: Qt.lighter(Kirigami.Theme.highlightColor, 1.5)
                    }

                    Accessible.role: Accessible.Chart
                }
            }

            ChartsControls.Legend {
                id: legend

                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }

                chart: lineChart

                spacing: Kirigami.Units.largeSpacing
                delegate: RowLayout {
                    id: legendDelegate

                    required property string name
                    required property string color

                    spacing: Kirigami.Units.smallSpacing

                    ChartsControls.LegendLayout.maximumWidth: implicitWidth

                    Rectangle {
                        color: legendDelegate.color
                        width: Kirigami.Units.smallSpacing
                        height: legendLabel.height
                    }
                    PlasmaComponents3.Label {
                        id: legendLabel
                        font: Kirigami.Theme.smallFont
                        text: legendDelegate.name
                        textFormat: Text.PlainText
                    }
                    PlasmaComponents3.Label {
                        font: Kirigami.Theme.smallFont
                        text: i18ndc("plasma_applet_org.kde.plasma.notifications", "Bytes per second", "%1/s", KCoreAddons.Format.formatByteSize(root.speed))
                        textFormat: Text.PlainText
                    }
                }

                RowLayout {
                    // A job that reports no elapsed time has no average to show, and every
                    // application that leaves the field out would read 0 B/s beside a live speed.
                    visible: root.averageSpeed > 0

                    PlasmaComponents3.Label {
                        font: Kirigami.Theme.smallFont
                        text: i18nd("plasma_applet_org.kde.plasma.notifications", "Average Speed")
                        textFormat: Text.PlainText
                    }
                    PlasmaComponents3.Label {
                        font: Kirigami.Theme.smallFont
                        text: i18ndc("plasma_applet_org.kde.plasma.notifications", "Bytes per second", "%1/s", KCoreAddons.Format.formatByteSize(root.averageSpeed))
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }

    RowLayout {
        id: progressRow
        visible: !chartContainer.visible
        anchors.fill: root
        // We want largeSpacing between the progress bar and the label
        spacing: Kirigami.Units.largeSpacing

        PlasmaComponents3.ProgressBar {
            id: progressBar

            Layout.fillWidth: true

            from: 0
            to: 100
            value: root.modelInterface.percentage
            // TODO do we actually need the window visible check? perhaps I do because it can be in popup or expanded plasmoid
            indeterminate: visible && Window.window && Window.window.visible && root.modelInterface.percentage < 1
                           && root.modelInterface.jobState === NotificationManager.Notifications.JobStateRunning
                           // is this too annoying?
                           && (root.modelInterface.jobDetails?.processedBytes === 0 || root.modelInterface.jobDetails?.totalBytes === 0)
                           && root.modelInterface.jobDetails?.processedFiles === 0
                           //&& modelInterface.jobDetails.processedDirectories === 0
        }

        PlasmaComponents3.Label {
            id: progressText

            visible: !progressBar.indeterminate
            // the || "0" is a workaround for the fact that 0 as number is falsey, and is wrongly considered a missing argument
            // BUG: 451807
            text: i18ndc("plasma_applet_org.kde.plasma.notifications", "Percentage of a job", "%1%", root.modelInterface.percentage || "0")
            textFormat: Text.PlainText
        }
    }
}
