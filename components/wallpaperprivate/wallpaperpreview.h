/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include <KConfigGroup>

#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <memory>

class KConfigLoader;
class QProcess;
class QTemporaryFile;

class WallpaperPreview : public QObject
{
    Q_OBJECT

public:
    explicit WallpaperPreview(QObject *parent = nullptr);
    ~WallpaperPreview() override;

    void setPreview(const QString &containmentId,
                    const QString &pluginId,
                    const QString &outputName,
                    const KConfigGroup &wallpaperConfig,
                    const QVariantMap &settings);
    void stop();
    bool isActive() const;

private:
    void startPreview();
    bool writePreviewConfig();
    void cleanupPreviewConfig();
    bool createConfigLoader();

    QString m_containmentId;
    QString m_pluginId;
    QString m_outputName;
    KConfigGroup m_wallpaperConfig;
    QVariantMap m_settings;
    std::unique_ptr<KConfigLoader> m_configLoader;
    std::unique_ptr<QTemporaryFile> m_previewConfigFile;
    QProcess *m_previewProcess = nullptr;
    QTimer m_previewTimer;
};
