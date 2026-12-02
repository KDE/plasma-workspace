/*
    SPDX-FileCopyrightText: 2019 Kai Uwe Broulik <kde@broulik.de>
    SPDX-License-Identifier: MIT
*/

#include "logind.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QProcess>
#include <cstdint>
#include <limits>
#include <utility>

using namespace Qt::StringLiterals;

const QString s_login1Service = QStringLiteral("org.freedesktop.login1");
const QString s_login1Path = QStringLiteral("/org/freedesktop/login1");
const QString s_dbusPropertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");
const QString s_login1ManagerInterface = QStringLiteral("org.freedesktop.login1.Manager");

Logind::Logind(QObject *parent)
    : QObject(parent)
{
    setIsUefi(QFileInfo(QStringLiteral("/sys/firmware/efi")).isDir());

    const auto getProperty = [this](const QString &property, auto callback) {
        QDBusMessage message = QDBusMessage::createMethodCall(s_login1Service, s_login1Path, s_dbusPropertiesInterface, QStringLiteral("Get"));
        message.setArguments({s_login1ManagerInterface, property});
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, callback = std::move(callback)]() mutable {
            QDBusPendingReply<QVariant> reply = *watcher;
            watcher->deleteLater();
            if (!reply.isError()) {
                callback(reply.value());
            }
        });
    };

    getProperty(QStringLiteral("RebootToFirmwareSetup"), [this](const QVariant &value) {
        setRebootToFirmwareSetup(value.toBool());
    });
    getProperty(QStringLiteral("RebootToBootLoaderMenu"), [this](const QVariant &value) {
        setRebootToBootLoaderMenu(value.toULongLong() != std::numeric_limits<uint64_t>::max());
    });
    getProperty(QStringLiteral("RebootToBootLoaderEntry"), [this](const QVariant &value) {
        const QString bootEntryId = value.toString();
        if (bootEntryId.isEmpty()) {
            return;
        }
        if (bootEntryId.contains(u"reboot-to-firmware-setup"_s)) {
            setRebootToFirmwareSetup(true);
            return;
        }

        auto *bootctl = new QProcess(this);
        connect(bootctl, &QProcess::finished, this, [this, bootEntryId, bootctl](int exitCode, QProcess::ExitStatus) {
            if (exitCode == 0) {
                const QJsonDocument output = QJsonDocument::fromJson(bootctl->readAllStandardOutput());
                for (const QJsonValue entry : output.array()) {
                    if (entry[u"id"_s].toString() == bootEntryId) {
                        const QJsonValue title = entry[u"showTitle"_s];
                        if (title.isString()) {
                            setRebootToBootLoaderEntry(title.toString());
                        }
                        break;
                    }
                }
            }
            bootctl->deleteLater();
        });
        bootctl->start(u"bootctl"_s, {u"list"_s, u"--json=short"_s});
    });
}

bool Logind::rebootToFirmwareSetup() const
{
    return m_rebootToFirmwareSetup;
}

bool Logind::isUefi() const
{
    return m_isUefi;
}

bool Logind::rebootToBootLoaderMenu() const
{
    return m_rebootToBootLoaderMenu;
}

QString Logind::rebootToBootLoaderEntry() const
{
    return m_rebootToBootLoaderEntry;
}

void Logind::setRebootToFirmwareSetup(bool value)
{
    if (m_rebootToFirmwareSetup != value) {
        m_rebootToFirmwareSetup = value;
        Q_EMIT rebootToFirmwareSetupChanged();
    }
}

void Logind::setIsUefi(bool value)
{
    if (m_isUefi != value) {
        m_isUefi = value;
        Q_EMIT isUefiChanged();
    }
}

void Logind::setRebootToBootLoaderMenu(bool value)
{
    if (m_rebootToBootLoaderMenu != value) {
        m_rebootToBootLoaderMenu = value;
        Q_EMIT rebootToBootLoaderMenuChanged();
    }
}

void Logind::setRebootToBootLoaderEntry(const QString &value)
{
    if (m_rebootToBootLoaderEntry != value) {
        m_rebootToBootLoaderEntry = value;
        Q_EMIT rebootToBootLoaderEntryChanged();
    }
}
