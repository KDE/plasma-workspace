/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2013 Martin Klapetek <mklapetek(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <optional>

#include <QColor>
#include <QQuickView>

class KConfigPropertyMap;
class QScreen;
class QQuickItem;

/*
 * WallpaperWindow shows the wallpaper, basically the wallpaper layer
 * that used to be in DesktopView. It uses LayerShell to show a full
 * screen window on the given layer.
 *
 * It also handles accent color extraction through Kirigami.ImageColors.
 *
 * The window will by default swallow any QExposeEvent until
 * setExposeEnabled is set to true. TransientImage only starts loading
 * images when an expose event arrives so it knows the final size and device
 * pixel ratio. Since we load the image synchronously, this may result
 * in the image views appearing one after the other. By not committing any
 * buffers until all windows are done, we avoid this and show them all
 * at more or less the same time.
 */
class WallpaperWindow : public QQuickView
{
    Q_OBJECT

public:
    enum class Layer {
        Wallpaper,
        Background,
        Bottom,
        Top,
    };
    Q_ENUM(Layer);

    WallpaperWindow(Layer layer, QScreen *screen, QQmlEngine *engine);

    QQuickItem *wallpaperItem() const;
    QString pluginId() const;
    QString containmentId() const;

    bool loading() const;

    QColor accentColor() const;
    bool accentColorReady() const;
    void setPrimaryScreen(bool primary);
    void setAccentColorFromWallpaperEnabled(bool enabled);

    void setup(QQuickItem *wallpaperItem, KConfigPropertyMap *config, const QString &containmentId, const QString &pluginId);

    void updateConfig(KConfigPropertyMap *config);

    void setExposeEnabled(bool enabled);

Q_SIGNALS:
    void loadingChanged();
    void accentColorChanged();
    void accentColorReadyChanged(bool ready);

protected:
    void exposeEvent(QExposeEvent *event) override;

private Q_SLOTS:
    void wallpaperAccentColorChanged();
    void wallpaperBackgroundColorChanged();
    void extractorStateChanged();

private:
    std::optional<QColor> wallpaperItemAccentColor() const;

    void ensureColorExtractor();
    void updateAccentColorSource();
    void updateAccentColor();

    QQuickItem *m_wallpaperItem = nullptr;
    KConfigPropertyMap *m_config = nullptr;
    QString m_containmentId;
    QString m_pluginId;

    QObject *m_colorExtractor = nullptr;
    std::optional<QColor> m_accentColor;
    std::optional<bool> m_accentColorReady;
    bool m_primaryScreen = false;
    bool m_accentColorFromWallpaperEnabled = false;

    bool m_pendingExpose = false;
    bool m_exposeEnabled = false;
};
