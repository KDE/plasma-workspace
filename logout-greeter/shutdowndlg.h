/*
    ksmserver - the KDE session management server

    SPDX-FileCopyrightText: 2000 Matthias Ettrich <ettrich@kde.org>

    SPDX-License-Identifier: MIT
*/

#pragma once

#include <QQuickView>

#include <sessionmanagement.h>

#include <KPackage/Package>

enum ShutdownType {
    /**
     * Select previous action or the default if it's the first time.
     */
    ShutdownTypeDefault = -1,
    /**
     * Only log out.
     */
    ShutdownTypeNone = 0,
    /**
     * Log out and reboot the machine.
     */
    ShutdownTypeReboot = 1,
    /**
     * Log out and halt the machine.
     */
    ShutdownTypeHalt = 2,
};

// The confirmation dialog
class KSMShutdownDlg : public QQuickView
{
    Q_OBJECT

public:
    KSMShutdownDlg(QQmlEngine *engine, ShutdownType sdtype, bool windowed, QScreen *screen);

    void init(const KPackage::Package &package);

private:
    bool m_windowed = false;
    SessionManagement m_session;
};
