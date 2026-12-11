/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "wallpaperwindow.h"

#include <LayerShellQt/Window>

#include <KConfigPropertyMap>

#include <QQuickItem>

WallpaperWindow::WallpaperWindow(QScreen *screen, QQmlEngine *engine)
    : QQuickView(engine, nullptr)
{
    setColor(Qt::black);
    setScreen(screen);

    if (auto layerShellWindow = LayerShellQt::Window::get(this)) {
        layerShellWindow->setScope(QStringLiteral("wallpaper"));
        layerShellWindow->setLayer(LayerShellQt::Window::LayerBackground);
        layerShellWindow->setExclusiveZone(-1);
        layerShellWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        layerShellWindow->setScreen(screen);
        layerShellWindow->setCloseOnDismissed(false);
        layerShellWindow->setActivateOnShow(false);
    }
}

QQuickItem *WallpaperWindow::wallpaperItem() const
{
    return m_wallpaperItem;
}

QString WallpaperWindow::pluginId() const
{
    return m_pluginId;
}

QString WallpaperWindow::containmentId() const
{
    return m_containmentId;
}

void WallpaperWindow::setup(QQuickItem *wallpaperItem, KConfigPropertyMap *config, const QString &containmentId, const QString &pluginId)
{
    m_wallpaperItem = wallpaperItem;
    m_config = config;
    m_containmentId = containmentId;
    m_pluginId = pluginId;
}

void WallpaperWindow::updateConfig(KConfigPropertyMap *config)
{
    Q_ASSERT(m_wallpaperItem);

    if (m_config) {
        m_config->deleteLater();
        m_config = nullptr;
    }

    m_config = config;
    // TODO what happens when this is null?
    m_wallpaperItem->setProperty("configuration", QVariant::fromValue(m_config));
}