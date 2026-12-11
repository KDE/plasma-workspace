/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QDBusContext>
#include <QList>
#include <QObject>
#include <QVariantMap>

class QQuickItem;

class WallpaperAdaptor : public QObject, protected QDBusContext
{
    Q_OBJECT

    Q_PROPERTY(QList<QVariantMap> ContextualActions READ contextualActions)

public:
    WallpaperAdaptor(const QString &objectPath, QObject *parent = nullptr);

    void handleWallpaperItem(QQuickItem *item);

    // DBus
    QList<QVariantMap> contextualActions() const;
    void TriggerContextualAction(const QString &actionId, const QVariantMap &platformData);
    void RequestOpenUrl(const QString &urlString, const QVariantMap &platformData);
    bool SupportsMimeType(const QString &mimeType) const;

private Q_SLOTS:
    void updateContextualActions();

private:
    QQuickItem *m_wallpaperItem = nullptr;
    QList<QVariantMap> m_contextualActions;
};