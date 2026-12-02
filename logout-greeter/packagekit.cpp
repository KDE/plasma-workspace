/*
    SPDX-FileCopyrightText: 2024 Thomas Duckworth<tduck973564@gmail.com>
    SPDX-License-Identifier: MIT
*/

#include "packagekit.h"

#include <QDBusPendingReply>
#include <QFileInfo>

#ifdef PACKAGEKIT_OFFLINE_UPDATES
#include <PackageKit/Daemon>
#endif

#include <debug.h>

using namespace Qt::StringLiterals;

namespace
{
#ifdef PACKAGEKIT_OFFLINE_UPDATES
constexpr auto PK_OFFLINE_PREPARED_FILENAME = "/var/lib/PackageKit/prepared-update"_L1;
constexpr auto PK_OFFLINE_PREPARED_UPGRADE_FILENAME = "/var/lib/PackageKit/prepared-upgrade"_L1;
constexpr auto PK_OFFLINE_TRIGGER_FILENAME = "/system-update"_L1;

QFileInfo systemdUpdateTriggerFileInfo()
{
    QFileInfo info(PK_OFFLINE_TRIGGER_FILENAME);
    if (info.exists() && info.isSymLink()) {
        return info;
    }
    return {};
}
#endif
} // namespace

PackageKit::PackageKit(QObject *parent)
    : QObject(parent)
{
#ifdef PACKAGEKIT_OFFLINE_UPDATES
    const QString updateFile = systemdUpdateTriggerFileInfo().symLinkTarget();
    m_updatePending = updateFile == PK_OFFLINE_PREPARED_FILENAME || updateFile == PK_OFFLINE_PREPARED_UPGRADE_FILENAME;
#endif
}

bool PackageKit::softwareUpdatePending() const
{
    return m_updatePending;
}

void PackageKit::setSoftwareUpdatePending(bool pending)
{
    if (m_updatePending != pending) {
        m_updatePending = pending;
        Q_EMIT softwareUpdatePendingChanged();
    }
}

void PackageKit::cancel()
{
#ifdef PACKAGEKIT_OFFLINE_UPDATES
    if (!softwareUpdatePending()) {
        return;
    }

    QDBusPendingReply<> call = ::PackageKit::Daemon::global()->offline()->cancel();
    call.waitForFinished();
    if (call.isError()) {
        qCWarning(LOGOUT_GREETER) << "Failed to cancel pending software update" << call.error().message();
    } else {
        setSoftwareUpdatePending(false);
    }
#endif
}

void PackageKit::triggerReboot()
{
    setTriggerAction(true);
}

void PackageKit::triggerPowerOff()
{
    setTriggerAction(false);
}

void PackageKit::setTriggerAction(bool reboot)
{
#ifdef PACKAGEKIT_OFFLINE_UPDATES
    const QString updateFile = systemdUpdateTriggerFileInfo().symLinkTarget();
    if (updateFile != PK_OFFLINE_PREPARED_FILENAME && updateFile != PK_OFFLINE_PREPARED_UPGRADE_FILENAME) {
        qCWarning(LOGOUT_GREETER) << "Update was attempted to be triggered without a pending update already existing";
        return;
    }

    const auto action = reboot ? ::PackageKit::Offline::Action::ActionReboot : ::PackageKit::Offline::Action::ActionPowerOff;
    QDBusPendingReply<> call;
    if (updateFile == PK_OFFLINE_PREPARED_FILENAME) {
        call = ::PackageKit::Daemon::global()->offline()->trigger(action);
    } else {
        call = ::PackageKit::Daemon::global()->offline()->triggerUpgrade(action);
    }
    call.waitForFinished();
    if (call.isError()) {
        qCWarning(LOGOUT_GREETER) << "Failed to trigger action after update" << call.error().message();
    }
#else
    Q_UNUSED(reboot);
#endif
}
