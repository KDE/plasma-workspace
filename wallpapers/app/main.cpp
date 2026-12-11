/*
 *  SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include <config-workspace.h>

#include <QQuickWindow>
#include <QSurfaceFormat>

#include "wallpaperapp.h"

int main(int argc, char **argv)
{
    QCoreApplication::setApplicationName(QStringLiteral("plasma-wallpaper"));

    auto format = QSurfaceFormat::defaultFormat();
    format.setOption(QSurfaceFormat::ResetNotification);
    QSurfaceFormat::setDefaultFormat(format);

    QCoreApplication::setApplicationVersion(QStringLiteral(WORKSPACE_VERSION_STRING));

    qputenv("QSG_TRANSIENT_IMAGES", "1");
    qputenv("QSG_ATLAS_WIDTH", "512");
    qputenv("QSG_ATLAS_HEIGHT", "512");
    WallpaperApp app(argc, argv);

    return app.exec();
}
