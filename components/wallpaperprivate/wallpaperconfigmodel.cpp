/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "wallpaperconfigmodel.h"

#include <KPackage/Package>
#include <KPackage/PackageLoader>

#include <QCollator>
#include <QDBusConnection>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

WallpaperConfigModel::WallpaperConfigModel(QObject *parent)
    : PlasmaQuick::ConfigModel(parent)
{
    auto bus = QDBusConnection::sessionBus();
    for (const QString &signal : {u"packageInstalled"_s, u"packageUpdated"_s, u"packageUninstalled"_s}) {
        bus.connect(QString(), u"/KPackage/Plasma/Wallpaper"_s, u"org.kde.plasma.kpackage"_s, signal, this, SLOT(repopulate()));
    }

    repopulate();
}

void WallpaperConfigModel::repopulate()
{
    clear();

    QList<KPackage::Package> packages;
    for (const KPluginMetaData &metadata : KPackage::PackageLoader::self()->listPackages(u"Plasma/Wallpaper"_s)) {
        KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(u"Plasma/Wallpaper"_s, metadata.pluginId());
        if (package.isValid()) {
            packages << package;
        }
    }

    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::sort(packages.begin(), packages.end(), [&collator](const auto &lhs, const auto &rhs) {
        return collator.compare(lhs.metadata().name(), rhs.metadata().name()) < 0;
    });

    for (const auto &package : std::as_const(packages)) {
        appendCategory(package.metadata().iconName(),
                       package.metadata().name(),
                       package.fileUrl("ui", u"config.qml"_s).toString(),
                       package.metadata().pluginId());
    }

    Q_EMIT wallpaperPluginsChanged();
}
