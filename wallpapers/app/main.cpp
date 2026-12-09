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

#if __has_include(<malloc.h>)
#include <malloc.h>
#include <unistd.h>
#endif

using namespace Qt::StringLiterals;

#if __has_include(<malloc.h>) && defined(__GLIBC__)
static void setupMalloc()
{
    // The default threshold is 128 * 1024, which can result in a large memory usage due to
    // fragmentation especially if we use the raster graphicssystem. On the other side if the
    // threshold is too low, free() starts to permanently ask the kernel about shrinking the heap.
    //
    // Setting M_TRIM_THRESHOLD also disables dynamic adjustment of M_MMAP_THRESHOLD, which is
    // important with wallpapers. The average amount of memory necessary to store a 4K wallpaper
    // is just under 32MB, the upper limit for M_MMAP_THRESHOLD. By disabling dynamic adjustment
    // of M_MMAP_THRESHOLD, we ensure that memory for wallpapers is allocated with direct mmaps
    // and released to the system individually without causing further fragmentation.
    const int pagesize = sysconf(_SC_PAGESIZE);
    mallopt(M_TRIM_THRESHOLD, 5 * pagesize);
}
#endif

int main(int argc, char **argv)
{
#if __has_include(<malloc.h>) && defined(__GLIBC__)
    setupMalloc();
#endif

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
