/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "wallpaperpreview.h"

#include "config-workspace.h"

#include <KConfig>
#include <KConfigLoader>
#include <KPackage/Package>
#include <KPackage/PackageLoader>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryFile>

using namespace Qt::StringLiterals;

WallpaperPreview::WallpaperPreview(QObject *parent)
    : QObject(parent)
{
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setInterval(100);
    connect(&m_previewTimer, &QTimer::timeout, this, &WallpaperPreview::startPreview);
}

WallpaperPreview::~WallpaperPreview()
{
    stop();
}

void WallpaperPreview::setPreview(const QString &containmentId,
                                  const QString &pluginId,
                                  const QString &outputName,
                                  const KConfigGroup &wallpaperConfig,
                                  const QVariantMap &settings)
{
    if (containmentId.isEmpty() || pluginId.isEmpty() || outputName.isEmpty()) {
        stop();
        return;
    }

    if (m_containmentId == containmentId && m_pluginId == pluginId && m_outputName == outputName) {
        m_wallpaperConfig = wallpaperConfig;
    } else {
        stop();
        m_containmentId = containmentId;
        m_pluginId = pluginId;
        m_outputName = outputName;
        m_wallpaperConfig = wallpaperConfig;

        if (!createConfigLoader()) {
            stop();
            return;
        }
    }

    m_settings = settings;
    if (m_previewProcess) {
        m_previewTimer.start();
    } else {
        m_previewTimer.stop();
        startPreview();
    }
}

void WallpaperPreview::startPreview()
{
    if (!m_configLoader || !m_wallpaperConfig.isValid() || m_outputName.isEmpty()) {
        return;
    }

    if (!m_previewConfigFile) {
        m_previewConfigFile = std::make_unique<QTemporaryFile>(QDir::tempPath() + "/plasma-wallpaper-preview-XXXXXX"_L1);
        if (!m_previewConfigFile->open()) {
            qWarning() << "Could not create temporary wallpaper preview config";
            m_previewConfigFile.reset();
            return;
        }
        m_previewConfigFile->setAutoRemove(true);
        m_previewConfigFile->close();
    }

    if (!writePreviewConfig()) {
        return;
    }

    if (m_previewProcess) {
        // plasma-wallpaper will pick up the config file changes in the running instance.
        return;
    }

    m_previewProcess = new QProcess(this);
    connect(m_previewProcess, &QProcess::errorOccurred, this, [process = m_previewProcess](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            qWarning() << "Could not start wallpaper preview:" << process->errorString();
            // TODO will we get a QProcess::finished still?
        } else if (error != QProcess::Crashed) {
            qWarning() << "Wallpaper preview process error:" << process->errorString();
        }
    });
    connect(m_previewProcess, &QProcess::finished, this, [this, process = m_previewProcess](int exitCode, QProcess::ExitStatus exitStatus) {
        Q_UNUSED(exitCode);
        Q_UNUSED(exitStatus);
        // TODO warn on error?
        process->deleteLater();
        if (m_previewProcess == process) {
            m_previewProcess = nullptr;
            cleanupPreviewConfig();
        }
    });
    const QStringList args = {u"-c"_s,
                              m_previewConfigFile->fileName(), //
                              u"-o"_s,
                              m_outputName, //
                              u"--no-dbus"_s,
                              u"--no-respawn"_s};
    m_previewProcess->start(QStringLiteral(PLASMA_WALLPAPER_EXECUTABLE), args);
}

bool WallpaperPreview::writePreviewConfig()
{
    auto config = KSharedConfig::openConfig(m_previewConfigFile->fileName(), KConfig::SimpleConfig);
    if (config->accessMode() != KConfig::ReadWrite) {
        qWarning() << "Temporary wallpaper preview config is not writable";
        return false;
    }

    // We preserve the config hierarchy including Containments so we can use the KConfigLoader/KConfigGroup as-is.
    KConfigGroup previewWallpaperConfig = config->group(u"Containments"_s).group(m_containmentId).group(u"Wallpaper"_s).group(m_pluginId);
    // copyTo() merges entries, clear preview-only keys first so reverting to an
    // implicit default removes the value from the temporary config as well.
    previewWallpaperConfig.deleteGroup();
    m_wallpaperConfig.copyTo(&previewWallpaperConfig);

    KConfigGroup greeterGroup(config, u"Greeter"_s); // key plasma-welcome looks for for custom config.
    greeterGroup.writeEntry(u"ContainmentId"_s, m_containmentId);
    greeterGroup.writeEntry(u"WallpaperPlugin"_s, m_pluginId);

    // We generate a preview config from the existing config plus whatever unsaved changes...
    KConfig *sourceConfig = m_wallpaperConfig.config();
    const auto items = m_configLoader->items();
    for (KConfigSkeletonItem *item : items) {
        const QVariant originalValue = item->property();
        const QVariant previewValue = m_settings.value(item->key(), originalValue);

        // Preserve the saved-value baseline so previewing doesn't mark settings saved.
        item->readConfig(sourceConfig);
        item->setProperty(previewValue);

        const KConfigBase::WriteConfigFlags writeFlags = item->writeFlags();
        item->setWriteFlags(KConfig::Normal);
        item->writeConfig(config.data());
        item->setWriteFlags(writeFlags);

        item->readConfig(sourceConfig);
        item->setProperty(originalValue);
    }

    config->sync();
    return true;
}

void WallpaperPreview::stop()
{
    m_previewTimer.stop();

    // TODO when switching from one plugin to the other we get a new plasma-wallpaper
    // window but because we already have the regular wallpaper underneath we actually
    // cross-fade which makes the background briefly visible underneath...
    if (m_previewProcess) {
        m_previewProcess->terminate();
        // TODO waitForFinished?
        m_previewProcess = nullptr; // QProcess::finished will deleteLater it.
    }

    cleanupPreviewConfig();

    m_configLoader.reset();
    m_containmentId.clear();
    m_pluginId.clear();
    m_outputName.clear();
    m_wallpaperConfig = {};
    m_settings.clear();
}

bool WallpaperPreview::isActive() const
{
    return m_previewProcess || m_previewTimer.isActive();
}

void WallpaperPreview::cleanupPreviewConfig()
{
    m_previewConfigFile.reset();
}

bool WallpaperPreview::createConfigLoader()
{
    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(u"Plasma/Wallpaper"_s);
    package.setDefaultPackageRoot(QStringLiteral(PLASMA_RELATIVE_DATA_INSTALL_DIR "/wallpapers"));
    package.setPath(m_pluginId);
    if (!package.isValid()) {
        qWarning() << "Could not load wallpaper package for preview:" << m_pluginId;
        return false;
    }

    if (KConfig *config = m_wallpaperConfig.config()) {
        config->reparseConfiguration();
    }

    const QString configPath = package.filePath("config"_ba, u"main.xml"_s);
    if (configPath.isEmpty()) {
        m_configLoader = std::make_unique<KConfigLoader>(m_wallpaperConfig, nullptr, this);
    } else {
        QFile configFile(configPath);
        m_configLoader = std::make_unique<KConfigLoader>(m_wallpaperConfig, &configFile, this);
    }
    return true;
}
