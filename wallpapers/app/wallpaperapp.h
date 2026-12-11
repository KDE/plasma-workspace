/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2013 Martin Klapetek <mklapetek(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QByteArray>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <KConfigWatcher>
#include <KSharedConfig>

#include <memory>
#include <optional>

class KConfigPropertyMap;
class KConfigGroup;
class OutputOrderWatcher;
class QScreen;
class QQmlEngine;
class WallpaperWindow;
class WallpaperAdaptor;

namespace KActivities
{
class Consumer;
}

class WallpaperApp : public QGuiApplication
{
    Q_OBJECT

public:
    explicit WallpaperApp(int &argc, char **argv);
    ~WallpaperApp() override;

private Q_SLOTS:
    void onWallpaperChanged(uint screenIdx);

private:
    struct WallpaperEntry {
        QString containmentId;
        QString plugin;
    };

    void activitiesStatusChanged();
    void updateScreens();
    void notifyReady();
    void scheduleConfigReload();
    void reloadConfig();
    void applyConfiguration();
    void onConfigChanged(const KConfigGroup &group, const QByteArrayList &names);

    std::optional<WallpaperEntry> wallpaperEntryForScreen(uint screenId) const;
    WallpaperWindow *createWindowForScreen(QScreen *screen);
    KConfigPropertyMap *createWallpaperConfig(WallpaperWindow *window, const WallpaperEntry &entry);
    bool setupWallpaperPlugin(WallpaperWindow *window, const WallpaperEntry &entry);
    void updateWindowConfiguration(WallpaperWindow *window, const WallpaperEntry &entry);
    void replaceWindow(QScreen *screen, const WallpaperEntry &entry);
    void discardWindow(WallpaperWindow *window);

    std::unique_ptr<OutputOrderWatcher> m_outputOrderWatcher;
    KActivities::Consumer *const m_activityConsumer = nullptr;
    QString m_output;
    QList<QScreen *> m_screens;
    QHash<QScreen *, WallpaperWindow *> m_windows;
    QHash<QScreen *, WallpaperAdaptor *> m_adaptors;
    QHash<QScreen *, uint> m_screenIds;
    std::shared_ptr<QQmlEngine> m_engine;
    KSharedConfig::Ptr m_config;
    KConfigWatcher::Ptr m_configWatcher;
    QTimer m_configReloadTimer;
    bool m_initialScreensCreated = false;
};
