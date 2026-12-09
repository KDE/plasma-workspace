/*
    SPDX-FileCopyrightText: 2009 Chani Armitage <chani@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "menu.h"

#include <QAction>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QVBoxLayout>

#include <KAuthorized>
#include <KGlobalAccel>
#include <KIO/CommandLauncherJob>
#include <KLocalizedString>
#include <KNotificationJobUiDelegate>
#include <KService>
#include <KTerminalLauncherJob>
#include <KWaylandExtras>
#include <PlasmaActivities/Consumer>
#include <QDebug>
#include <QIcon>
#include <QQmlListProperty>
#include <QScreen>

#include <Plasma/Containment>
#include <Plasma/Corona>

#include "krunner_interface.h"
#include "kworkspace.h"
#include <sessionmanagement.h>

using namespace Qt::StringLiterals;

ContextMenu::ContextMenu(QObject *parent, const QVariantList &args)
    : Plasma::ContainmentActions(parent, args)
    , m_session(new SessionManagement(this))
{
}

ContextMenu::~ContextMenu() = default;

void ContextMenu::restore(const KConfigGroup &config)
{
    Plasma::Containment *c = containment();
    Q_ASSERT(c);

    m_actions.clear();
    m_actionOrder.clear();
    QHash<QString, bool> actions;
    QSet<QString> disabled;

    // clang-format off
    // because it really wants to mangle this nice aligned list
    if (c->containmentType() == Plasma::Containment::Panel || c->containmentType() == Plasma::Containment::CustomPanel) {
        m_actionOrder << QStringLiteral("add widgets")
                      << QStringLiteral("_context")
                      << QStringLiteral("configure")
                      << QStringLiteral("remove");
    } else {
        actions.insert(QStringLiteral("configure shortcuts"), false);
        m_actionOrder << QStringLiteral("_context")
                      << QStringLiteral("_sep1")
                      << QStringLiteral("configure shortcuts")
                      << QStringLiteral("_open_terminal")
                      << QStringLiteral("_run_command")
                      << QStringLiteral("add widgets")
                      << QStringLiteral("_add panel")
                      << QStringLiteral("manage activities")
                      << QStringLiteral("remove");

        if (c->containmentType() == Plasma::Containment::Desktop) {
            m_actionOrder << QStringLiteral("desktop edit mode");
        } else {
            m_actionOrder << QStringLiteral("edit mode");
        }

        m_actionOrder << QStringLiteral("_sep2")
                      << QStringLiteral("_lock_screen")
                      << QStringLiteral("_logout")
                      << QStringLiteral("_sep3")
                      << QStringLiteral("_wallpaper")
                      << QStringLiteral("_sep4")
                      << QStringLiteral("configure")
                      << QStringLiteral("_display_settings");
        disabled.insert(QStringLiteral("add widgets"));
        disabled.insert(QStringLiteral("_add panel"));
        disabled.insert(QStringLiteral("configure shortcuts"));
        disabled.insert(QStringLiteral("_open_terminal"));
        disabled.insert(QStringLiteral("_run_command"));
        disabled.insert(QStringLiteral("_lock_screen"));
        disabled.insert(QStringLiteral("_logout"));
    }
    // clang-format on

    for (const QString &name : std::as_const(m_actionOrder)) {
        actions.insert(name, !disabled.contains(name));
    }

    QHashIterator<QString, bool> it(actions);
    while (it.hasNext()) {
        it.next();
        m_actions.insert(it.key(), config.readEntry(it.key(), it.value()));
    }

    maybeMonitorWallpaperActions();

    // everything below should only happen once, so check for it
    if (!m_runCommandAction) {
        m_runCommandAction = new QAction(i18nc("plasma_containmentactions_contextmenu", "Show KRunner"), this);
        m_runCommandAction->setIcon(QIcon::fromTheme(QStringLiteral("plasma-search")));
        m_runCommandAction->setShortcut(KGlobalAccel::self()->globalShortcut(QStringLiteral("org.kde.krunner.desktop"), QStringLiteral("_launch")).value(0));
        connect(m_runCommandAction, &QAction::triggered, this, &ContextMenu::runCommand);

        m_openTerminalAction = new QAction(i18n("Open Terminal"), this);
        m_openTerminalAction->setIcon(QIcon::fromTheme(u"utilities-terminal-symbolic"_s));
        connect(m_openTerminalAction, &QAction::triggered, this, &ContextMenu::openTerminal);

        m_lockScreenAction = new QAction(i18nc("plasma_containmentactions_contextmenu", "Lock Screen"), this);
        m_lockScreenAction->setIcon(QIcon::fromTheme(QStringLiteral("system-lock-screen")));
        m_lockScreenAction->setShortcut(KGlobalAccel::self()->globalShortcut(QStringLiteral("ksmserver"), QStringLiteral("Lock Session")).value(0));
        m_lockScreenAction->setEnabled(m_session->canLock());
        connect(m_session, &SessionManagement::canLockChanged, this, [this]() {
            m_lockScreenAction->setEnabled(m_session->canLock());
        });
        connect(m_lockScreenAction, &QAction::triggered, m_session, &SessionManagement::lock);

        m_logoutAction = new QAction(i18nc("plasma_containmentactions_contextmenu", "Show Logout Screen"), this);
        m_logoutAction->setIcon(QIcon::fromTheme(QStringLiteral("system-log-out")));
        m_logoutAction->setShortcut(KGlobalAccel::self()->globalShortcut(QStringLiteral("ksmserver"), QStringLiteral("Show Logout Prompt")).value(0));
        connect(m_logoutAction, &QAction::triggered, this, &ContextMenu::startLogout);

        m_configureDisplaysAction = new QAction(i18nc("plasma_containmentactions_contextmenu", "Display Configuration"), this);
        m_configureDisplaysAction->setIcon(QIcon::fromTheme(QStringLiteral("preferences-desktop-display")));
        connect(m_configureDisplaysAction, &QAction::triggered, this, &ContextMenu::configureDisplays);

        m_separator1 = new QAction(this);
        m_separator1->setSeparator(true);
        m_separator2 = new QAction(this);
        m_separator2->setSeparator(true);
        m_separator3 = new QAction(this);
        m_separator3->setSeparator(true);
        m_separator4 = new QAction(this);
        m_separator4->setSeparator(true);
    }
}

QList<QAction *> ContextMenu::contextualActions()
{
    Plasma::Containment *cont = containment();
    Q_ASSERT(cont);
    QList<QAction *> actions;
    for (const QString &name : std::as_const(m_actionOrder)) {
        if (!m_actions.value(name)) {
            continue;
        }

        if (name == QLatin1String("_context")) {
            actions << cont->contextualActions();
        }
        if (name == QLatin1String("_wallpaper")) {
            if (QString outputName = currentOutputName(); !outputName.isEmpty()) {
                outputName.replace('-'_L1, '_'_L1);
                const QString objectPath = u"/org/kde/plasma/wallpaper/views/%1"_s.arg(outputName);
                if (m_wallpaperActionsObjectPath != objectPath) {
                    setWallpaperActions(objectPath, m_wallpaperActionsByPath.value(objectPath));
                }
            }

            actions << m_wallpaperActions;
        } else if (QAction *a = action(name)) {
            // Bug 364292: show "Remove this Panel" option only when panelcontroller is opened
            if (name != QLatin1String("remove") || cont->isUserConfiguring()
                || (cont->containmentType() != Plasma::Containment::Panel && cont->containmentType() != Plasma::Containment::CustomPanel
                    && cont->corona()->immutability() != Plasma::Types::Mutable)) {
                actions << a;
            }
        }
    }

    return actions;
}

QAction *ContextMenu::action(const QString &name)
{
    Plasma::Containment *c = containment();
    Q_ASSERT(c);
    if (name == QLatin1String("_sep1")) {
        return m_separator1;
    } else if (name == QLatin1String("_sep2")) {
        return m_separator2;
    } else if (name == QLatin1String("_sep3")) {
        return m_separator3;
    } else if (name == QLatin1String("_sep4")) {
        return m_separator4;
    } else if (name == QLatin1String("_add panel")) {
        if (c->corona() && c->corona()->immutability() == Plasma::Types::Mutable) {
            return c->corona()->action(QStringLiteral("add panel"));
        }
    } else if (name == QLatin1String("_run_command")) {
        if (KAuthorized::authorizeAction(QStringLiteral("run_command")) && KAuthorized::authorize(QStringLiteral("run_command"))) {
            return m_runCommandAction;
        }
    } else if (name == QLatin1String("_open_terminal")) {
        if (KAuthorized::authorizeAction(QStringLiteral("shell_access"))) {
            return m_openTerminalAction;
        }
    } else if (name == QLatin1String("_lock_screen")) {
        if (KAuthorized::authorizeAction(QStringLiteral("lock_screen"))) {
            return m_lockScreenAction;
        }
    } else if (name == QLatin1String("_logout")) {
        if (KAuthorized::authorize(QStringLiteral("logout"))) {
            return m_logoutAction;
        }
    } else if (name == QLatin1String("_display_settings")) {
        if (KAuthorized::authorizeControlModule(QStringLiteral("kcm_kscreen.desktop")) && KService::serviceByStorageId(QStringLiteral("kcm_kscreen"))) {
            return m_configureDisplaysAction;
        }
    } else if (name == QLatin1String("edit mode")) {
        if (c->corona()) {
            return c->corona()->action(QStringLiteral("edit mode"));
        }
    } else if (name == QLatin1String("manage activities")) {
        if (c->corona()) {
            // Don't show the action if there's only one activity since in this
            // case it's clear that the user doesn't use activities
            if (KActivities::Consumer().activities().length() == 1) {
                return nullptr;
            }

            return c->corona()->action(QStringLiteral("manage activities"));
        }
    } else {
        // FIXME: remove action: make removal of current activity possible
        return c->internalAction(name);
    }
    return nullptr;
}

void ContextMenu::openTerminal()
{
    if (!KAuthorized::authorizeAction(QStringLiteral("shell_access"))) {
        return;
    }
    auto job = new KTerminalLauncherJob(QString());
    job->setWorkingDirectory(QDir::homePath());
    job->start();
}

void ContextMenu::runCommand()
{
    if (!KAuthorized::authorizeAction(QStringLiteral("run_command"))) {
        return;
    }

    QString interface(QStringLiteral("org.kde.krunner"));
    org::kde::krunner::App krunner(interface, QStringLiteral("/App"), QDBusConnection::sessionBus());
    krunner.display();
}

void ContextMenu::startLogout()
{
    m_session->requestLogoutPrompt();
}

QString ContextMenu::currentOutputName()
{
    // HACK Get name of current screen...
    QString outputName;
    const QRectF currentScreenGeometry = containment()->screenGeometry();
    const auto screens = qGuiApp->screens();
    for (auto *screen : screens) {
        if (screen->geometry() == currentScreenGeometry) {
            return screen->name();
        }
    }
    return {};
}

void ContextMenu::setWallpaperActions(const QString &objectPath, const QList<QVariantMap> &actions)
{
    qDeleteAll(m_wallpaperActions);
    m_wallpaperActions.clear();
    m_wallpaperActionsObjectPath = objectPath;

    for (const QVariantMap &actionMap : actions) {
        const QString actionId = actionMap.value(u"actionId"_s).toString();
        auto *action = new QAction(actionMap.value(u"text"_s).toString(), this);
        if (const QString iconName = actionMap.value(u"iconName"_s).toString(); !iconName.isEmpty()) {
            action->setIcon(QIcon::fromTheme(iconName));
        }
        action->setToolTip(actionMap.value(u"toolTip"_s).toString());
        action->setCheckable(actionMap.value(u"checkable"_s).toBool());
        action->setChecked(actionMap.value(u"checked"_s).toBool());
        QList<QKeySequence> shortcuts;
        const QStringList shortcutStrings = actionMap.value(u"shortcuts"_s).toStringList();
        for (const QString &shortcutString : shortcutStrings) {
            shortcuts.append(QKeySequence::fromString(shortcutString, QKeySequence::PortableText));
        }
        action->setShortcuts(shortcuts);

        connect(action, &QAction::triggered, this, [this, actionId, objectPath] {
            KWaylandExtras::xdgActivationToken(nullptr, u"org.kde.plasma.wallpaper"_s).then(this, [actionId, objectPath](const QString &activationToken) {
                QVariantMap platformData;
                if (!activationToken.isEmpty()) {
                    platformData.insert(u"activation-token"_s, activationToken);
                }
                QDBusMessage msg =
                    QDBusMessage::createMethodCall(u"org.kde.plasma.wallpaper"_s, objectPath, u"org.kde.plasma.wallpaper.View"_s, u"TriggerContextualAction"_s);
                msg.setArguments({actionId, platformData});
                QDBusConnection::sessionBus().call(msg, QDBus::Block);
            });
        });
        m_wallpaperActions << action;
    }
}

void ContextMenu::onWallpaperPropertiesChanged(const QString &interfaceName,
                                               const QVariantMap &changedProperties,
                                               const QStringList &invalidatedProperties,
                                               const QDBusMessage &message)
{
    Q_UNUSED(invalidatedProperties); // TODO?

    if (!m_listeningForWallpaperActions || interfaceName != "org.kde.plasma.wallpaper.View"_L1 || !changedProperties.contains("ContextualActions"_L1)) {
        return;
    }

    const auto actions = qdbus_cast<QList<QVariantMap>>(changedProperties.value(u"ContextualActions"_s));
    const QString objectPath = message.path();
    m_wallpaperActionsByPath.insert(objectPath, actions);

    QString outputName = currentOutputName();
    outputName.replace('-'_L1, '_'_L1);
    const QString currentObjectPath = outputName.isEmpty() ? QString() : u"/org/kde/plasma/wallpaper/views/%1"_s.arg(outputName);
    if (objectPath == currentObjectPath) {
        setWallpaperActions(objectPath, actions);
    }
}

void ContextMenu::maybeMonitorWallpaperActions()
{
    const bool enabled = m_actions.value(u"_wallpaper"_s);

    if (!enabled) {
        if (m_listeningForWallpaperActions) {
            QDBusConnection::sessionBus().disconnect(u"org.kde.plasma.wallpaper"_s,
                                                     QString(),
                                                     u"org.freedesktop.DBus.Properties"_s,
                                                     u"PropertiesChanged"_s,
                                                     this,
                                                     SLOT(onWallpaperPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
            m_listeningForWallpaperActions = false;
        }
        m_wallpaperActionsByPath.clear();
        setWallpaperActions({}, {});
        return;
    }

    if (m_listeningForWallpaperActions) {
        return;
    }

    m_listeningForWallpaperActions = QDBusConnection::sessionBus().connect(u"org.kde.plasma.wallpaper"_s,
                                                                           QString(),
                                                                           u"org.freedesktop.DBus.Properties"_s,
                                                                           u"PropertiesChanged"_s,
                                                                           this,
                                                                           SLOT(onWallpaperPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
    if (m_listeningForWallpaperActions) {
        cacheCurrentWallpaperActions();
    } else {
        qWarning() << "Failed to listen for wallpaper contextual actions";
    }
}

void ContextMenu::cacheCurrentWallpaperActions()
{
    if (QString outputName = currentOutputName(); !outputName.isEmpty()) {
        outputName.replace('-'_L1, '_'_L1);
        const QString objectPath = u"/org/kde/plasma/wallpaper/views/%1"_s.arg(outputName);
        QDBusMessage msg = QDBusMessage::createMethodCall(u"org.kde.plasma.wallpaper"_s, objectPath, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        msg.setArguments({u"org.kde.plasma.wallpaper.View"_s, u"ContextualActions"_s});

        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, objectPath](QDBusPendingCallWatcher *watcher) {
            const QDBusPendingReply<QDBusVariant> reply = *watcher;
            watcher->deleteLater();

            if (!m_listeningForWallpaperActions) {
                return;
            }
            if (reply.isError()) {
                qWarning() << "Failed to get wallpaper actions:" << reply.error().name() << reply.error().message();
                return;
            }

            // A PropertiesChanged signal may have arrived while the initial Get was in flight.
            if (!m_wallpaperActionsByPath.contains(objectPath)) {
                const auto actions = qdbus_cast<QList<QVariantMap>>(reply.value().variant());
                m_wallpaperActionsByPath.insert(objectPath, actions);

                QString currentOutputName = this->currentOutputName();
                currentOutputName.replace('-'_L1, '_'_L1);
                const QString currentObjectPath = currentOutputName.isEmpty() ? QString() : u"/org/kde/plasma/wallpaper/views/%1"_s.arg(currentOutputName);
                if (objectPath == currentObjectPath) {
                    setWallpaperActions(objectPath, actions);
                }
            }
        });
    }
}

void ContextMenu::configureDisplays()
{
    const QString outputName = currentOutputName();
    QStringList args;
    args << QStringLiteral("kcm_kscreen");
    if (!outputName.isEmpty()) {
        args << QStringLiteral("--args");
        // KShell::quoteArg?
        args << QStringLiteral("--output=%1").arg(outputName);
    }

    auto job = new KIO::CommandLauncherJob(QStringLiteral("systemsettings"), args);
    job->setDesktopName(QStringLiteral("systemsettings"));
    job->setUiDelegate(new KNotificationJobUiDelegate(KJobUiDelegate::AutoErrorHandlingEnabled));
    job->start();
}

QWidget *ContextMenu::createConfigurationInterface(QWidget *parent)
{
    auto *widget = new QWidget(parent);
    auto *lay = new QVBoxLayout();
    widget->setLayout(lay);
    widget->setWindowTitle(i18nc("plasma_containmentactions_contextmenu", "Configure Contextual Menu Plugin"));
    m_buttons = new QButtonGroup(widget);
    m_buttons->setExclusive(false);

    for (const QString &name : std::as_const(m_actionOrder)) {
        QCheckBox *item = nullptr;

        if (name == QLatin1String("_context")) {
            item = new QCheckBox(widget);
            // FIXME better text
            item->setText(i18nc("plasma_containmentactions_contextmenu", "[Other Actions]"));
        } else if (name == QLatin1String("_wallpaper")) {
            item = new QCheckBox(widget);
            item->setText(i18nc("plasma_containmentactions_contextmenu", "Wallpaper Actions"));
            item->setIcon(QIcon::fromTheme(QStringLiteral("user-desktop")));
        } else if (name == QLatin1String("_sep1") || name == QLatin1String("_sep2") || name == QLatin1String("_sep3") || name == QLatin1String("_sep4")) {
            item = new QCheckBox(widget);
            item->setText(i18nc("plasma_containmentactions_contextmenu", "[Separator]"));
        } else {
            QAction *a = action(name);
            if (a) {
                item = new QCheckBox(widget);
                item->setText(a->text());
                item->setIcon(a->icon());
            }
        }

        if (item) {
            item->setChecked(m_actions.value(name));
            item->setProperty("actionName", name);
            lay->addWidget(item);
            m_buttons->addButton(item);
        }
    }

    return widget;
}

void ContextMenu::configurationAccepted()
{
    QList<QAbstractButton *> buttons = m_buttons->buttons();
    QListIterator<QAbstractButton *> it(buttons);
    while (it.hasNext()) {
        QAbstractButton *b = it.next();
        if (b) {
            m_actions.insert(b->property("actionName").toString(), b->isChecked());
        }
    }
    maybeMonitorWallpaperActions();
}

void ContextMenu::save(KConfigGroup &config)
{
    QHashIterator<QString, bool> it(m_actions);
    while (it.hasNext()) {
        it.next();
        config.writeEntry(it.key(), it.value());
    }
}

K_PLUGIN_CLASS_WITH_JSON(ContextMenu, "plasma-containmentactions-contextmenu.json")

#include "menu.moc"
#include "moc_menu.cpp"
