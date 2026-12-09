/*
 * SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "wallpaperviewadaptor.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QMetaObject>
#include <QQmlListProperty>
#include <QQuickItem>

#include <KWindowSystem>

#include "debug.h"

#include "viewadaptor.h"

using namespace Qt::StringLiterals;

WallpaperViewAdaptor::WallpaperViewAdaptor(const QString &objectPath, QObject *parent)
    : QObject(parent)
    , m_objectPath(objectPath)
{
    qDBusRegisterMetaType<QVariantMap>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    new ViewAdaptor(this);
    QDBusConnection::sessionBus().registerObject(objectPath, this);
}

void WallpaperViewAdaptor::handleWallpaperItem(QQuickItem *item)
{
    if (m_wallpaperItem) {
        disconnect(m_wallpaperItem, nullptr, this, nullptr);
    }

    m_wallpaperItem = item;

    if (m_wallpaperItem) {
        // clang-format off: keep SIGNAL signature normalized.
        connect(m_wallpaperItem, SIGNAL(contextualActionsChanged(QList<QAction*>)), this, SLOT(updateContextualActions()));
        // clang-format on
    }
    updateContextualActions();
    // TODO connect destroyed etc?
}

void WallpaperViewAdaptor::updateContextualActions()
{
    QList<QVariantMap> actions;

    if (m_wallpaperItem) {
        auto actionsList = m_wallpaperItem->property("contextualActions").value<QQmlListProperty<QAction>>();
        for (int i = 0, count = actionsList.count(&actionsList); i < count; ++i) {
            QAction *action = actionsList.at(&actionsList, i);

            const auto shortcuts = action->shortcuts();
            QStringList shortcutStrings;
            shortcutStrings.reserve(shortcuts.size());
            for (const auto &shortcut : action->shortcuts()) {
                shortcutStrings.append(shortcut.toString(QKeySequence::PortableText));
            }

            QVariantMap actionMap{
                {u"actionId"_s, !action->objectName().isEmpty() ? action->objectName() : QString::number(i + 1)},
                {u"text"_s, action->text()},
                {u"iconName"_s, action->icon().name()}, // TODO pixmaps?
                {u"toolTip"_s, action->toolTip()},
                {u"shortcuts"_s, shortcutStrings},
                {u"checkable"_s, action->isCheckable()},
                {u"checked"_s, action->isChecked()},
            };

            actions << actionMap;
        }
    }

    if (m_contextualActions == actions) {
        return;
    }

    m_contextualActions = actions;

    QDBusMessage message = QDBusMessage::createSignal(m_objectPath, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    message.setArguments({
        u"org.kde.plasma.wallpaper.View"_s,
        QVariantMap{{u"ContextualActions"_s, QVariant::fromValue(m_contextualActions)}},
        QStringList{},
    });
    QDBusConnection::sessionBus().send(message);
}

QList<QVariantMap> WallpaperViewAdaptor::contextualActions() const
{
    return m_contextualActions;
}

void WallpaperViewAdaptor::TriggerContextualAction(const QString &actionId, const QVariantMap &platformData)
{
    if (actionId.isEmpty()) {
        sendErrorReply(QDBusError::InvalidArgs);
        return;
    }

    if (!m_wallpaperItem) {
        return;
    }

    if (const QString activationToken = platformData.value(u"activation-token"_s).toString(); !activationToken.isEmpty()) {
        KWindowSystem::setCurrentXdgActivationToken(activationToken);
    }

    auto actionsList = m_wallpaperItem->property("contextualActions").value<QQmlListProperty<QAction>>();
    for (int i = 0, count = actionsList.count(&actionsList); i < count; ++i) {
        QAction *action = actionsList.at(&actionsList, i);
        if (action->objectName() == actionId || actionId == QString::number(i + 1)) {
            action->trigger();
            return;
        }
    }

    // TODO better error
    qCWarning(WALLPAPER_APP) << "Tried to invoke" << actionId << "which we don't know";
    sendErrorReply(QDBusError::InternalError);
}

void WallpaperViewAdaptor::RequestOpenUrl(const QString &urlString, const QVariantMap &platformData)
{
    const QUrl url(urlString);

    if (!url.isValid()) {
        sendErrorReply(QDBusError::InvalidArgs);
        return;
    }

    if (!m_wallpaperItem) {
        return; // TODO dbus error?
    }

    // TODO do we need this? "open url" sounds like bringing up a file dialog but it's not, really.
    if (const QString activationToken = platformData.value(u"activation-token"_s).toString(); !activationToken.isEmpty()) {
        KWindowSystem::setCurrentXdgActivationToken(activationToken);
    }

    qCritical() << "REQ OPENNN" << m_wallpaperItem;

    // Ewww can we make wallpaperitem semi public?
    if (!QMetaObject::invokeMethod(m_wallpaperItem, "openUrlRequested", url)) {
        sendErrorReply(QDBusError::InternalError);
        return;
    }
}
