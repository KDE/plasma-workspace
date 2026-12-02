/*
    SPDX-FileCopyrightText: 2024 Thomas Duckworth<tduck973564@gmail.com>
    SPDX-License-Identifier: MIT
*/

#pragma once

#include <QObject>
#include <qqmlregistration.h>

class PackageKitIntegration : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(PackageKit)
    QML_SINGLETON
    Q_PROPERTY(bool softwareUpdatePending READ softwareUpdatePending NOTIFY softwareUpdatePendingChanged)

public:
    explicit PackageKitIntegration(QObject *parent = nullptr);

    bool softwareUpdatePending() const;

    Q_INVOKABLE void cancel();
    Q_INVOKABLE void triggerReboot();
    Q_INVOKABLE void triggerPowerOff();

Q_SIGNALS:
    void softwareUpdatePendingChanged();

private:
    void setSoftwareUpdatePending(bool pending);
    void setTriggerAction(bool reboot);

    bool m_updatePending = false;
};
