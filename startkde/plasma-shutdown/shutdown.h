/*
    ksmserver - the KDE session management server

    SPDX-FileCopyrightText: 2018 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: MIT
*/

#pragma once

#include <QDBusUnixFileDescriptor>
#include <QObject>
#include <memory>

class KNotification;
struct ShutdownInhibition;

enum ShutdownType {
    ShutdownTypeNone = 0,
    ShutdownTypeReboot = 1,
    ShutdownTypeHalt = 2,
    ShutdownTypeLogout = 3,
};

class Shutdown : public QObject
{
    Q_OBJECT
public:
    Shutdown(QObject *parent = nullptr);
    ~Shutdown() override;
    void logout();
    void logoutAndShutdown();
    void logoutAndReboot();
    void saveSession();
private Q_SLOTS:
    void logoutCancelled();
    void logoutComplete();
    void ksmServerComplete();

private:
    bool prepareLogout(ShutdownType shutdownType);
    void startLogout();
    void notifyShutdownInhibited(ShutdownType shutdownType, const ShutdownInhibition &inhibition);
    void runShutdownScripts();
    void inhibitLidSwitch();
    void powerActionFailed();
    void closeWindows();
    bool usingSystemdManagedSession();
    ShutdownType m_shutdownType = ShutdownTypeNone;
    std::unique_ptr<KNotification> m_inhibitedNotification;
    QDBusUnixFileDescriptor m_lidSwitchInhibitor;
};
