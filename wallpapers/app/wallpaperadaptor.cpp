/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "wallpaperadaptor.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QMetaObject>
#include <QQmlListProperty>
#include <QQuickItem>

#include "debug.h"

#include "viewadaptor.h"

using namespace Qt::StringLiterals;

WallpaperAdaptor::WallpaperAdaptor(const QString &objectPath, QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<QVariantMap>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    new ViewAdaptor(this);
    QDBusConnection::sessionBus().registerObject(objectPath, this);
}

void WallpaperAdaptor::handleWallpaperItem(QQuickItem *item)
{
    if (m_wallpaperItem) {
        disconnect(m_wallpaperItem, nullptr, this, nullptr);
    }

    m_wallpaperItem = item;

    connect(m_wallpaperItem, SIGNAL(contextualActionsChanged(QQmlListProperty<QAction>)), this, SLOT(updateContextualActions()));
    updateContextualActions();
    // TODO connect destroyed etc?
}

void WallpaperAdaptor::updateContextualActions()
{
    QList<QVariantMap> actions;

    if (m_wallpaperItem) {
        auto actionsList = m_wallpaperItem->property("contextualActions").value<QQmlListProperty<QAction>>();
        for (int i = 0, count = actionsList.count(&actionsList); i < count; ++i) {
            QAction *action = actionsList.at(&actionsList, i);

            QVariantMap actionMap{
                {u"actionId"_s, !action->objectName().isEmpty() ? action->objectName() : QString::number(i + 1)},
                {u"text"_s, action->text()}, //
                {u"iconName"_s, action->icon().name()}, // TODO pixmaps?
                {u"toolTip"_s, action->toolTip()} //
                // TODO shortcut?
                // TODO checkable?
            };

            actions << actionMap;
        }
    }

    if (m_contextualActions == actions) {
        return;
    }

    m_contextualActions = actions;
    // TODO emit DBus PropertiesChanged.
}

QList<QVariantMap> WallpaperAdaptor::contextualActions() const
{
    return m_contextualActions;
}

void WallpaperAdaptor::TriggerContextualAction(const QString &actionId, const QVariantMap &platformData)
{
    Q_UNUSED(platformData); // TODO xdg activation

    if (actionId.isEmpty()) {
        sendErrorReply(QDBusError::InvalidArgs);
        return;
    }

    if (!m_wallpaperItem) {
        return;
    }

    auto actionsList = m_wallpaperItem->property("contextualActions").value<QQmlListProperty<QAction>>();
    for (int i = 0, count = actionsList.count(&actionsList); i < count; ++i) {
        QAction *action = actionsList.at(&actionsList, i);
        if (action->objectName() == actionId || actionId == QString::number(i + 1)) {
            action->trigger();
            break;
        }
    }

    // TODO better error
    qCWarning(WALLPAPER_APP) << "Tried to invoke" << actionId << "which we don't know";
    sendErrorReply(QDBusError::InternalError);
}

void WallpaperAdaptor::RequestOpenUrl(const QString &urlString, const QVariantMap &platformData)
{
    Q_UNUSED(platformData); // TODO xdg activation

    const QUrl url(urlString);

    if (!url.isValid()) {
        sendErrorReply(QDBusError::InvalidArgs);
        return;
    }

    if (!m_wallpaperItem) {
        return; // TODO dbus error?
    }

    // Ewww can we make wallpaperitem semi public?
    if (!QMetaObject::invokeMethod(m_wallpaperItem, "openUrlRequested", url)) {
        sendErrorReply(QDBusError::InternalError);
        return;
    }
}

bool WallpaperAdaptor::SupportsMimeType(const QString &mimeType) const
{
    bool ret = false;
    if (!QMetaObject::invokeMethod(m_wallpaperItem, "supportsMimetype", qReturnArg(ret), mimeType)) {
        sendErrorReply(QDBusError::InternalError);
        return false;
    }
    return ret;
}