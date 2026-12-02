/*
    SPDX-FileCopyrightText: 2026 David Edmundson
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "logoutinhibitionsmodel.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <KService>

#include <utility>

using namespace Qt::StringLiterals;

static const QString s_portalService = u"org.freedesktop.impl.portal.desktop.kde"_s;
static const QString s_sessionStatePath = u"/org/kde/SessionState"_s;
static const QString s_sessionStateInterface = u"org.kde.SessionState"_s;

LogoutInhibitionsModel::LogoutInhibitionsModel(QObject *parent)
    : QAbstractListModel(parent)
{
    qDBusRegisterMetaType<LogoutInhibition>();
    qDBusRegisterMetaType<QList<LogoutInhibition>>();
    load();
}

bool LogoutInhibitionsModel::finishedLoading() const
{
    return m_finishedLoading;
}

int LogoutInhibitionsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_inhibitions.size());
}

QVariant LogoutInhibitionsModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, QAbstractItemModel::CheckIndexOption::IndexIsValid)) {
        return {};
    }

    const LogoutInhibition &inhibition = m_inhibitions.at(index.row());
    switch (role) {
    case AppIdRole:
        return inhibition.appId;
    case AppNameRole:
        if (const KService::Ptr service = serviceForAppId(inhibition.appId)) {
            return service->name();
        }
        return {};
    case AppIconRole:
        if (const KService::Ptr service = serviceForAppId(inhibition.appId)) {
            return service->icon();
        }
        return {};
    case WindowRole:
        return inhibition.window;
    case ReasonRole:
        return inhibition.reason;
    default:
        return {};
    }
}

KService::Ptr LogoutInhibitionsModel::serviceForAppId(const QString &appId) const
{
    const auto it = m_serviceCache.constFind(appId);
    if (it != m_serviceCache.constEnd()) {
        return *it;
    }

    const KService::Ptr service = KService::serviceByDesktopName(appId);
    m_serviceCache.insert(appId, service);
    return service;
}

QHash<int, QByteArray> LogoutInhibitionsModel::roleNames() const
{
    return {
        {AppIdRole, "appId"},
        {AppNameRole, "appName"},
        {AppIconRole, "appIcon"},
        {ReasonRole, "reason"},
    };
}

void LogoutInhibitionsModel::load()
{
    QDBusMessage message = QDBusMessage::createMethodCall(s_portalService, s_sessionStatePath, s_sessionStateInterface, u"queryCanEndSession"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        QDBusPendingReply<QList<LogoutInhibition>> reply = *watcher;
        watcher->deleteLater();

        QList<LogoutInhibition> inhibitions;
        if (!reply.isError()) {
            inhibitions = reply.value();
        }

        beginResetModel();
        m_inhibitions = inhibitions;
        endResetModel();

        if (!m_finishedLoading) {
            m_finishedLoading = true;
            Q_EMIT finishedLoadingChanged();
        }
    });
}
