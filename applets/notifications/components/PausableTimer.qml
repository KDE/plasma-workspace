/*
    SPDX-FileCopyrightText: 2026 Artem Grinev <agrinev98@gmail.com>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

/*
 * A one-shot timer that can be paused and resumed.
 */
QtObject {
    id: root

    enum TimerState {
        Stopped,
        Running,
        Paused
    }

    // Full time until the timer triggers; the timer starts over when it changes
    property int duration

    property int state: TimerState.Stopped

    readonly property bool active: state !== PausableTimer.Stopped
    readonly property bool running: timer.running
    readonly property int interval: timer.interval

    signal triggered

    function reset() {
        timer.remaining = duration;
        if (timer.running) {
            timer.restarting = true;
            timer.restart();
            timer.restarting = false;
        }
    }

    onDurationChanged: reset()
    onStateChanged: {
        if (state === PausableTimer.Stopped) {
            timer.remaining = duration;
        }
    }
    

    readonly property Timer __timer: Timer {
        id: timer

        // Time left when the timer was last started, and when that was
        property int remaining: root.duration
        property double startedAt: 0
        property bool restarting: false

        interval: remaining
        repeat: false
        running: root.state === PausableTimer.Running && root.duration > 0

        onRunningChanged: {
            if (running) {
                startedAt = Date.now();
            } else if (root.state === PausableTimer.Paused && !restarting) {
                remaining = Math.max(1, remaining - (Date.now() - startedAt));
            }
        }
        onTriggered: {
            root.state = PausableTimer.Stopped;
            root.triggered();
        }
    }
}
