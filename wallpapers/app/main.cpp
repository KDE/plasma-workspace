/*
 *  SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include <config-workspace.h>

#include <QQuickWindow>
#include <QSurfaceFormat>

#include <KAboutData>
#include <KLocalizedString>

#include "wallpaperapp.h"

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QCoreApplication::setApplicationName(QStringLiteral("plasma-wallpaper"));
    KLocalizedString::setApplicationDomain(QByteArrayLiteral(TRANSLATION_DOMAIN));

    auto format = QSurfaceFormat::defaultFormat();
    format.setOption(QSurfaceFormat::ResetNotification);
    QSurfaceFormat::setDefaultFormat(format);

    KAboutData aboutData(u"plasma-wallpaper"_s,
                         i18n("Plasma Wallpaper"),
                         QStringLiteral(WORKSPACE_VERSION_STRING),
                         i18n("Wallpaper renderer for the Plasma desktop"),
                         KAboutLicense::GPL);
    KAboutData::setApplicationData(aboutData);

    // qputenv("QSG_TRANSIENT_IMAGES", "1");
    // qputenv("QSG_ATLAS_WIDTH", "512");
    // qputenv("QSG_ATLAS_HEIGHT", "512");

    WallpaperApp app(argc, argv);

    return app.exec();
}
