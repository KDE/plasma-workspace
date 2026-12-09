/*
    SPDX-FileCopyrightText: 2009 Chani Armitage <chani@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <QButtonGroup>
#include <QDBusMessage>
#include <QHash>
#include <plasma/containmentactions.h>

class SessionManagement;

class ContextMenu : public Plasma::ContainmentActions
{
    Q_OBJECT
public:
    explicit ContextMenu(QObject *parent, const QVariantList &args);
    ~ContextMenu() override;

    void restore(const KConfigGroup &) override;

    QList<QAction *> contextualActions() override;
    QAction *action(const QString &name);

    QWidget *createConfigurationInterface(QWidget *parent) override;
    void configurationAccepted() override;
    void save(KConfigGroup &config) override;

public Q_SLOTS:
    void openTerminal();
    void runCommand();
    void startLogout();
    void configureDisplays();

private Q_SLOTS:
    void onWallpaperPropertiesChanged(const QString &interfaceName,
                                      const QVariantMap &changedProperties,
                                      const QStringList &invalidatedProperties,
                                      const QDBusMessage &message);

private:
    QString currentOutputName();
    void setWallpaperActions(const QString &objectPath, const QList<QVariantMap> &actions);
    void maybeMonitorWallpaperActions();
    void cacheCurrentWallpaperActions();

    QAction *m_openTerminalAction = nullptr;
    QAction *m_runCommandAction = nullptr;
    QAction *m_lockScreenAction = nullptr;
    QAction *m_logoutAction = nullptr;
    QAction *m_configureDisplaysAction = nullptr;
    QAction *m_separator1 = nullptr;
    QAction *m_separator2 = nullptr;
    QAction *m_separator3 = nullptr;
    QAction *m_separator4 = nullptr;

    // action name and whether it is enabled or not
    QHash<QString, bool> m_actions;
    QStringList m_actionOrder;
    QButtonGroup *m_buttons = nullptr;
    SessionManagement *const m_session;
    QList<QAction *> m_wallpaperActions;
    QHash<QString, QList<QVariantMap>> m_wallpaperActionsByPath;
    QString m_wallpaperActionsObjectPath;
    bool m_listeningForWallpaperActions = false;
};
