/*
    SPDX-FileCopyrightText: 2018 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QQuickItem>
#include <QWindow>

#include <Plasma/Applet>

class QRect;

class InputDisabler : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    Q_INVOKABLE void makeTransparentForInput(QQuickItem *item);
};

class NotificationApplet : public Plasma::Applet
{
    Q_OBJECT

    Q_PROPERTY(QWindow *focussedPlasmaDialog READ focussedPlasmaDialog NOTIFY focussedPlasmaDialogChanged)
    Q_PROPERTY(QQuickItem *systemTrayRepresentation READ systemTrayRepresentation CONSTANT)

public:
    explicit NotificationApplet(QObject *parent, const KPluginMetaData &data, const QVariantList &args);
    ~NotificationApplet() override;

    void init() override;
    void configChanged() override;

    QWindow *focussedPlasmaDialog() const;
    QQuickItem *systemTrayRepresentation() const;

    /*!
     * Open the given URL using KIO::OpenUrlJob
     *
     * Qt.openUrlExternally goes via the portal but for Plasma any
     * additional indirection is a source of potential problems.
     *
     * This method also allows to supply a mimeType, if already known
     * in advance from e.g. FileInfo, which speeds up the launch.
     * It also uses KNotificationJobUiDelegate.
     *
     * \param url The URL to open
     * \param mimeType The mime type, if known in advance
     */
    Q_INVOKABLE void openUrl(const QUrl &url, const QString &mimeType = QString()) const;

Q_SIGNALS:
    void focussedPlasmaDialogChanged();
};
