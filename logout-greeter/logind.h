/*
    SPDX-FileCopyrightText: 2019 Kai Uwe Broulik <kde@broulik.de>
    SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: MIT
*/

#pragma once

#include <QObject>
#include <QString>
#include <qqmlregistration.h>

class Logind : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool rebootToFirmwareSetup READ rebootToFirmwareSetup NOTIFY rebootToFirmwareSetupChanged FINAL)
    Q_PROPERTY(bool isUefi READ isUefi NOTIFY isUefiChanged FINAL)
    Q_PROPERTY(bool rebootToBootLoaderMenu READ rebootToBootLoaderMenu NOTIFY rebootToBootLoaderMenuChanged FINAL)
    Q_PROPERTY(QString rebootToBootLoaderEntry READ rebootToBootLoaderEntry NOTIFY rebootToBootLoaderEntryChanged FINAL)

public:
    explicit Logind(QObject *parent = nullptr);

    bool rebootToFirmwareSetup() const;
    bool isUefi() const;
    bool rebootToBootLoaderMenu() const;
    QString rebootToBootLoaderEntry() const;

Q_SIGNALS:
    void rebootToFirmwareSetupChanged();
    void isUefiChanged();
    void rebootToBootLoaderMenuChanged();
    void rebootToBootLoaderEntryChanged();

private:
    void setRebootToFirmwareSetup(bool value);
    void setIsUefi(bool value);
    void setRebootToBootLoaderMenu(bool value);
    void setRebootToBootLoaderEntry(const QString &value);

    bool m_rebootToFirmwareSetup = false;
    bool m_isUefi = false;
    bool m_rebootToBootLoaderMenu = false;
    QString m_rebootToBootLoaderEntry;
};
