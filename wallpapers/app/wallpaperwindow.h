/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2013 Martin Klapetek <mklapetek(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QQuickView>

class KConfigPropertyMap;
class QScreen;

class WallpaperWindow : public QQuickView
{
    Q_OBJECT

public:
    WallpaperWindow(QScreen *screen, QQmlEngine *engine);

    QQuickItem *wallpaperItem() const;
    QString pluginId() const;
    QString containmentId() const;

    void setup(QQuickItem *wallpaperItem, KConfigPropertyMap *config, const QString &containmentId, const QString &pluginId);

    void updateConfig(KConfigPropertyMap *config);

private:
    QQuickItem *m_wallpaperItem = nullptr;
    KConfigPropertyMap *m_config = nullptr;
    QString m_containmentId;
    QString m_pluginId;
};