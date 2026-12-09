/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2013 Martin Klapetek <mklapetek(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QByteArray>
#include <QCommandLineParser>
#include <QDBusContext>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <KConfigWatcher>
#include <KSharedConfig>

#include <memory>
#include <optional>

#include "wallpaperwindow.h"

class KConfigPropertyMap;
class KConfigGroup;
class KDirWatch;
class OutputOrderWatcher;
class QScreen;
class QQmlEngine;

class WallpaperViewAdaptor;

namespace KActivities
{
class Consumer;
}

class WallpaperApp : public QGuiApplication, protected QDBusContext
{
    Q_OBJECT

    Q_PROPERTY(uint AccentColor READ accentColor NOTIFY accentColorChanged)

public:
    explicit WallpaperApp(int &argc, char **argv);
    ~WallpaperApp() override;

    // DBus
    uint accentColor();
    void ReloadConfiguration();

Q_SIGNALS:
    void accentColorChanged();

private Q_SLOTS:
    void onWallpaperChanged(uint screenIdx);

private:
    struct WallpaperEntry {
        QString containmentId;
        QString plugin;
    };

    void activitiesStatusChanged();
    void updateScreens();
    void initConfig(const QStringList &configNames);
    void scheduleConfigReload();
    void reloadConfig();
    void applyConfiguration();
    void onConfigChanged(const KConfigGroup &group, const QByteArrayList &names);

    std::optional<WallpaperEntry> wallpaperEntryForScreen(uint screenId) const;
    WallpaperWindow *createWindowForScreen(QScreen *screen);
    WallpaperWindow *primaryScreenWindow() const;
    KConfigPropertyMap *createWallpaperConfig(WallpaperWindow *window, const WallpaperEntry &entry);

    bool setupWallpaperPlugin(WallpaperWindow *window, const WallpaperEntry &entry);
    void updateWindowConfiguration(WallpaperWindow *window, const WallpaperEntry &entry);
    void replaceWindow(QScreen *screen, const WallpaperEntry &entry);
    void discardWindow(WallpaperWindow *window);

    void wallpaperLoadingChanged();

    void updateAccentColorFromWallpaperEnabled();
    void notifyAccentColorChanged();

    std::unique_ptr<OutputOrderWatcher> m_outputOrderWatcher;
    KActivities::Consumer *m_activityConsumer = nullptr;
    QString m_output;

    std::shared_ptr<QQmlEngine> m_engine;

    WallpaperWindow::Layer m_defaultLayer = WallpaperWindow::Layer::Wallpaper;
    QList<QScreen *> m_screens;
    QHash<QScreen *, WallpaperWindow *> m_windows;
    QHash<QScreen *, WallpaperViewAdaptor *> m_adaptors;
    QHash<QScreen *, uint> m_screenIds;

    KConfigWatcher::Ptr m_globalConfigWatcher; // global config for accent color setting.
    bool m_useDBus = true;
    bool m_forceImageAnimation = false;
    bool m_accentColorFromWallpaperEnabled = false;

    bool m_usesCustomConfig = false;
    KSharedConfig::Ptr m_config; // actual wallpaper config.
    KConfigWatcher::Ptr m_configWatcher;
    KDirWatch *m_configDirWatch = nullptr;
    QTimer m_configReloadTimer;

    std::optional<uint> m_lastAccentColor;
    std::optional<bool> m_lastAccentColorReady;
    QPointer<WallpaperWindow> m_lastAccentColorWindow;
    QList<QDBusMessage> m_accentColorRequests;

    bool m_initialScreensCreated = false;
    bool m_ready = false;
};
