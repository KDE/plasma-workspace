/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "wallpaperwindow.h"

#include <LayerShellQt/Window>

#include <KConfigPropertyMap>

#include <QCoreApplication>
#include <QQmlComponent>
#include <QQuickItem>

using namespace Qt::StringLiterals;

WallpaperWindow::WallpaperWindow(Layer layer, QScreen *screen, QQmlEngine *engine)
    : QQuickView(engine, nullptr)
{
    setColor(Qt::black);
    setScreen(screen);

    if (auto layerShellWindow = LayerShellQt::Window::get(this)) {
        if (layer == Layer::Top) {
            layerShellWindow->setLayer(LayerShellQt::Window::LayerTop);
        } else if (layer == Layer::Bottom) {
            layerShellWindow->setLayer(LayerShellQt::Window::LayerBottom);
        } else {
            layerShellWindow->setLayer(LayerShellQt::Window::LayerBackground);
            if (layer == Layer::Wallpaper) {
                layerShellWindow->setScope(QStringLiteral("wallpaper"));
            }
        }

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

bool WallpaperWindow::loading() const
{
    return m_wallpaperItem ? m_wallpaperItem->property("loading").toBool() : false;
}

std::optional<QColor> WallpaperWindow::wallpaperItemAccentColor() const
{
    if (m_wallpaperItem) {
        const QColor explicitAccentColor = m_wallpaperItem->property("accentColor").value<QColor>();
        if (explicitAccentColor.isValid() && explicitAccentColor != Qt::transparent) {
            return explicitAccentColor;
        }
    }
    return std::nullopt;
}

QColor WallpaperWindow::accentColor() const
{
    if (const auto wallpaperColor = wallpaperItemAccentColor()) {
        return *wallpaperColor;
    }

    if (m_colorExtractor) {
        return m_colorExtractor->property("accentColor").value<QColor>();
    }

    return Qt::transparent;
}

bool WallpaperWindow::accentColorReady() const
{
    return wallpaperItemAccentColor() || (m_colorExtractor && m_colorExtractor->property("ready").toBool());
}

void WallpaperWindow::setPrimaryScreen(bool primary)
{
    if (m_primaryScreen == primary) {
        return;
    }
    m_primaryScreen = primary;
    updateAccentColorSource();
}

void WallpaperWindow::setAccentColorFromWallpaperEnabled(bool enabled)
{
    if (m_accentColorFromWallpaperEnabled == enabled) {
        return;
    }
    m_accentColorFromWallpaperEnabled = enabled;
    updateAccentColorSource();
}

void WallpaperWindow::setup(QQuickItem *wallpaperItem, KConfigPropertyMap *config, const QString &containmentId, const QString &pluginId)
{
    if (m_wallpaperItem == wallpaperItem) {
        return;
    }

    if (m_wallpaperItem) {
        disconnect(m_wallpaperItem, nullptr, this, nullptr);
    }
    if (m_colorExtractor) {
        m_colorExtractor->deleteLater();
        m_colorExtractor = nullptr;
    }
    m_accentColor.reset();
    m_accentColorReady.reset();

    m_wallpaperItem = wallpaperItem;
    if (m_wallpaperItem) {
        connect(m_wallpaperItem, SIGNAL(isLoadingChanged()), this, SIGNAL(loadingChanged()));
        connect(m_wallpaperItem, SIGNAL(backgroundColorChanged(QColor)), this, SLOT(wallpaperBackgroundColorChanged()));
        connect(m_wallpaperItem, SIGNAL(accentColorChanged()), this, SLOT(wallpaperAccentColorChanged()));
    }

    m_config = config;
    m_containmentId = containmentId;
    m_pluginId = pluginId;

    wallpaperBackgroundColorChanged();
    updateAccentColorSource();
}

void WallpaperWindow::wallpaperAccentColorChanged()
{
    if (m_colorExtractor && !wallpaperItemAccentColor()) {
        QMetaObject::invokeMethod(m_colorExtractor, "update");
    }
    updateAccentColorSource();
}

void WallpaperWindow::wallpaperBackgroundColorChanged()
{
    QColor color;
    if (m_wallpaperItem) {
        color = m_wallpaperItem->property("backgroundColor").value<QColor>();
    }
    if (color.isValid()) {
        setColor(color);
    }
}

void WallpaperWindow::ensureColorExtractor()
{
    if (m_colorExtractor) {
        return;
    }

    QQmlComponent component(engine());
    component.loadFromModule(u"org.kde.plasma.wallpaper.private"_s, u"AccentColorExtractor"_s);
    QObject *extractor = component.createWithInitialProperties({{QStringLiteral("source"), QVariant::fromValue(m_wallpaperItem)}}, rootContext());
    if (!extractor) {
        qWarning() << "Failed to create wallpaper accent color extractor:" << component.errors();
        return;
    }

    extractor->setParent(this);
    connect(extractor, SIGNAL(accentColorChanged()), this, SLOT(extractorStateChanged()));
    connect(extractor, SIGNAL(readyChanged()), this, SLOT(extractorStateChanged()));
    m_colorExtractor = extractor;
}

void WallpaperWindow::extractorStateChanged()
{
    updateAccentColor();
}

void WallpaperWindow::updateAccentColorSource()
{
    if (!m_primaryScreen || !m_accentColorFromWallpaperEnabled || !m_wallpaperItem || wallpaperItemAccentColor()) {
        if (m_colorExtractor) {
            m_colorExtractor->deleteLater();
            m_colorExtractor = nullptr;
        }
    } else {
        ensureColorExtractor();
    }

    updateAccentColor();
}

void WallpaperWindow::updateAccentColor()
{
    const QColor color = accentColor();
    const bool ready = accentColorReady();
    const bool colorChanged = m_accentColor != color;
    const bool readyChanged = m_accentColorReady != ready;
    if (!colorChanged && !readyChanged) {
        return;
    }
    m_accentColor = color;
    m_accentColorReady = ready;
    Q_EMIT accentColorChanged();
    if (readyChanged) {
        Q_EMIT accentColorReadyChanged(ready);
    }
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

void WallpaperWindow::setExposeEnabled(bool enabled)
{
    if (m_exposeEnabled == enabled) {
        return;
    }

    m_exposeEnabled = enabled;
    if (!m_pendingExpose) {
        return;
    }

    m_pendingExpose = false;
    QExposeEvent event{QRegion{QRect{QPoint{0, 0}, size()}}};
    qApp->sendEvent(this, &event);
}

void WallpaperWindow::exposeEvent(QExposeEvent *event)
{
    if (!m_exposeEnabled) {
        m_pendingExpose = true;
        event->ignore(); // does this help?
        return;
    }

    QQuickView::exposeEvent(event);
}
