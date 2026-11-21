/*
 * SPDX-FileCopyrightText: 2026 Niccolò Venerandi <niccolo@venerandi.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "ejectaction.h"

#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>

#include <KLocalizedString>

EjectAction::EjectAction(const std::shared_ptr<StorageInfo> &storageInfo, const std::shared_ptr<StateInfo> &stateInfo, QObject *parent)
    : ActionInterface(storageInfo, stateInfo, parent)
    , m_isOpticalDisc(m_storageInfo->device().is<Solid::OpticalDisc>())
{
    connect(m_stateInfo.get(), &StateInfo::stateChanged, this, &EjectAction::updateIsValid);
}

EjectAction::~EjectAction() = default;

QString EjectAction::name() const
{
    return QStringLiteral("Eject");
}

void EjectAction::triggered()
{
    Solid::Device device = m_storageInfo->device();
    auto *drive = device.as<Solid::OpticalDrive>();
    if (!drive) {
        drive = device.parent().as<Solid::OpticalDrive>();
    }
    if (drive) {
        drive->eject();
    }
}

bool EjectAction::isValid() const
{
    // When the disc is mounted, the default action already ejects it
    return m_isOpticalDisc && !m_stateInfo->isMounted();
}

void EjectAction::updateIsValid()
{
    Q_EMIT isValidChanged(name(), isValid());
}

QString EjectAction::icon() const
{
    return QStringLiteral("media-eject");
}

QString EjectAction::text() const
{
    return i18n("Eject");
}

#include "moc_ejectaction.cpp"
