/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <PlasmaQuick/ConfigModel>

class WallpaperConfigModel : public PlasmaQuick::ConfigModel
{
    Q_OBJECT

public:
    explicit WallpaperConfigModel(QObject *parent = nullptr);

public Q_SLOTS:
    void repopulate();

Q_SIGNALS:
    void wallpaperPluginsChanged();
};
