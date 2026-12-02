/*
    SPDX-FileCopyrightText: 2026 David Edmundson
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <QAbstractListModel>
#include <QDBusArgument>
#include <QHash>
#include <QMetaType>
#include <QString>

#include <KService>

#include <qqmlregistration.h>

struct LogoutInhibition {
    QString appId;
    QString window;
    QString reason;
};

inline QDBusArgument &operator<<(QDBusArgument &argument, const LogoutInhibition &inhibition)
{
    argument.beginStructure();
    argument << inhibition.appId << inhibition.window << inhibition.reason;
    argument.endStructure();
    return argument;
}

inline const QDBusArgument &operator>>(const QDBusArgument &argument, LogoutInhibition &inhibition)
{
    argument.beginStructure();
    argument >> inhibition.appId >> inhibition.window >> inhibition.reason;
    argument.endStructure();
    return argument;
}

Q_DECLARE_METATYPE(LogoutInhibition)

class LogoutInhibitionsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool finishedLoading READ finishedLoading NOTIFY finishedLoadingChanged)

public:
    enum Role {
        AppIdRole = Qt::UserRole + 1,
        AppNameRole,
        AppIconRole,
        WindowRole,
        ReasonRole,
    };
    Q_ENUM(Role)

    explicit LogoutInhibitionsModel(QObject *parent = nullptr);

    bool finishedLoading() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void finishedLoadingChanged();

private:
    void load();
    KService::Ptr serviceForAppId(const QString &appId) const;
    QList<LogoutInhibition> m_inhibitions;
    mutable QHash<QString, KService::Ptr> m_serviceCache;
    bool m_finishedLoading = false;
};
