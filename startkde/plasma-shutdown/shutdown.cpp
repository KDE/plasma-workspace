#include "shutdown.h"
#include "shutdownadaptor.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusReply>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#include <KLocalizedString>
#include <KNotification>

#include "debug.h"
#include "ksmserver_interface.h"
#include "kwin_interface.h"
#include "sessionmanagementbackend.h"

#include "config.h"

Shutdown::Shutdown(QObject *parent)
    : QObject(parent)
{
    // handle the obscure case where we are started but the caller doesn't call any of the shutdown methods
    QTimer::singleShot(100, this, [this]() {
        if (m_shutdownType == ShutdownTypeNone && !m_inhibitedNotification) {
            qCWarning(PLASMA_SESSION) << "No shutdown type specified, quitting";
            qApp->quit();
            return;
        }
    });
    new ShutdownAdaptor(this);
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/Shutdown"), QStringLiteral("org.kde.Shutdown"), this);
    QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.Shutdown"));
}

Shutdown::~Shutdown()
{
    m_inhibitedNotification.reset();
}

void Shutdown::logout()
{
    if (prepareLogout(ShutdownTypeLogout)) {
        startLogout();
    }
}

void Shutdown::logoutAndShutdown()
{
    if (!prepareLogout(ShutdownTypeHalt)) {
        return;
    }

    SessionBackend::self()->checkInhibition(SessionBackend::PowerAction::PowerOff, this, [this](const ShutdownInhibition &inhibition) {
        if (inhibition.inhibited) {
            m_shutdownType = ShutdownTypeNone;
            notifyShutdownInhibited(ShutdownTypeHalt, inhibition);
            return;
        }
        startLogout();
    });
}

void Shutdown::logoutAndReboot()
{
    if (!prepareLogout(ShutdownTypeReboot)) {
        return;
    }

    SessionBackend::self()->checkInhibition(SessionBackend::PowerAction::Reboot, this, [this](const ShutdownInhibition &inhibition) {
        if (inhibition.inhibited) {
            m_shutdownType = ShutdownTypeNone;
            notifyShutdownInhibited(ShutdownTypeReboot, inhibition);
            return;
        }
        startLogout();
    });
}

bool Shutdown::prepareLogout(ShutdownType shutdownType)
{
    // Ignore a second concurrent request instead of racing a duplicate flow
    // against the first one (BUG: 525911).
    if (m_shutdownType != ShutdownTypeNone) {
        qCWarning(PLASMA_SESSION) << "Logout already in progress, ignoring duplicate request";
        return false;
    }

    m_shutdownType = shutdownType;
    return true;
}

void Shutdown::startLogout()
{
    OrgKdeKSMServerInterfaceInterface ksmserverIface(QStringLiteral("org.kde.ksmserver"), QStringLiteral("/KSMServer"), QDBusConnection::sessionBus());
    ksmserverIface.setTimeout(
        INT32_MAX); // KSMServer closeSession can take a long time to reply, as apps may have prompts.  Value corresponds to DBUS_TIMEOUT_INFINITE

    auto closeSessionReply = ksmserverIface.closeSession();
    auto watcher = new QDBusPendingCallWatcher(closeSessionReply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [closeSessionReply, watcher, this]() {
        watcher->deleteLater();
        if (closeSessionReply.isError()) {
            qCInfo(PLASMA_SESSION) << "ksmserver failed to complete logout with error" << closeSessionReply.error().name() << " continuining with shutdown";
            ksmServerComplete();
            return;
        }
        if (closeSessionReply.value()) {
            ksmServerComplete();
        } else {
            logoutCancelled();
        }
    });
}

void Shutdown::notifyShutdownInhibited(ShutdownType shutdownType, const ShutdownInhibition &inhibition)
{
    const QString title =
        shutdownType == ShutdownTypeReboot ? i18nc("@title:notification", "Cannot Restart") : i18nc("@title:notification", "Cannot Shut Down");
    const QString text = inhibition.inhibitors.isEmpty() ? i18nc("@info:status", "An unknown application is currently preventing it.")
                                                        : SessionManagement::formatShutdownInhibitors(inhibition.inhibitors);

    m_inhibitedNotification.reset();
    m_inhibitedNotification = std::make_unique<KNotification>(QStringLiteral("cancellogout"));
    m_inhibitedNotification->setAutoDelete(false);
    m_inhibitedNotification->setComponentName(QStringLiteral("plasma_workspace"));
    m_inhibitedNotification->setTitle(title);
    m_inhibitedNotification->setText(text.toHtmlEscaped());
    m_inhibitedNotification->setIconName(QStringLiteral("system-shutdown"));
    m_inhibitedNotification->setUrgency(KNotification::CriticalUrgency);
    connect(m_inhibitedNotification.get(), &KNotification::closed, this, [this]() {
        // Deleting the notification may emit closed() synchronously.
        if (m_inhibitedNotification && m_shutdownType == ShutdownTypeNone) {
            qApp->quit();
        }
    });
    m_inhibitedNotification->sendEvent();
}

void Shutdown::saveSession()
{
    const KConfigGroup c(KSharedConfig::openConfig(QStringLiteral("ksmserverrc")), QStringLiteral("General"));

    if (c.readEntry("loginMode", "restorePreviousLogout") != QLatin1String("restoreSavedSession")) {
        qCWarning(PLASMA_SESSION) << "Manual save requested, but this does not match ksmserverrc settings. Ignoring";
        return;
    }

    OrgKdeKSMServerInterfaceInterface ksmserver(QStringLiteral("org.kde.ksmserver"), QStringLiteral("/KSMServer"), QDBusConnection::sessionBus());
    ksmserver.saveCurrentSession(); // note this is an async call, we just don't need to keep in sync or handle the result

    int ret = QProcess::execute(QStringLiteral(PLASMA_FALLBACK_SESSION_SAVE_BIN));
    if (ret) {
        qCWarning(PLASMA_SESSION) << "plasma-fallback-session-save failed with return code" << ret;
    }
    qApp->quit();
}

void Shutdown::ksmServerComplete()
{
    // Tell portal session monitors the session is ending
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.impl.portal.desktop.kde"),
                                              QStringLiteral("/org/kde/SessionState"),
                                              QStringLiteral("org.kde.SessionState"),
                                              QStringLiteral("endSession"));
    // No portal running means no monitors to tell
    msg.setAutoStartService(false);
    // Close windows only once the state change went out
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (watcher->isError()) {
            qCDebug(PLASMA_SESSION) << "Could not end the portal session:" << watcher->error().message();
        }
        closeWindows();
    });
}

void Shutdown::closeWindows()
{
    const KConfigGroup c(KSharedConfig::openConfig(QStringLiteral("ksmserverrc")), QStringLiteral("General"));

    if (c.readEntry("loginMode", "restorePreviousLogout") == QLatin1String("restorePreviousLogout")) {
        // Now record windows that are not session managed
        int ret = QProcess::execute(QStringLiteral(PLASMA_FALLBACK_SESSION_SAVE_BIN));
        if (ret) {
            qCWarning(PLASMA_SESSION) << "plasma-fallback-session-save failed with return code" << ret;
        }
    }

    OrgKdeKWinSessionInterface kwinInterface(QStringLiteral("org.kde.KWin"), QStringLiteral("/Session"), QDBusConnection::sessionBus());
    kwinInterface.setTimeout(INT32_MAX);
    auto reply = kwinInterface.closeWaylandWindows();
    auto watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        OrgKdeKSMServerInterfaceInterface ksmserverIface(QStringLiteral("org.kde.ksmserver"), QStringLiteral("/KSMServer"), QDBusConnection::sessionBus());
        auto reply = QDBusReply<bool>(*watcher);
        if (!reply.isValid()) {
            qCWarning(PLASMA_SESSION) << "KWin failed to complete logout";
            ksmserverIface.resetLogout();
            logoutCancelled();
            return;
        }
        if (reply.value()) {
            logoutComplete();
        } else {
            ksmserverIface.resetLogout();
            logoutCancelled();
        }
    });
}

void Shutdown::logoutCancelled()
{
    m_shutdownType = ShutdownTypeNone;
    qApp->quit();
}

bool Shutdown::usingSystemdManagedSession()
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                              QStringLiteral("/org/freedesktop/systemd1"),
                                              QStringLiteral("org.freedesktop.systemd1.Manager"),
                                              QStringLiteral("GetUnit"));
    msg << QStringLiteral("plasma-workspace.target");

    QDBusReply<QDBusObjectPath> reply = QDBusConnection::sessionBus().call(msg);
    if (!reply.isValid()) {
        return false;
    } else {
        msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                             reply.value().path(),
                                             QStringLiteral("org.freedesktop.DBus.Properties"),
                                             QStringLiteral("Get"));
        msg << QStringLiteral("org.freedesktop.systemd1.Unit") << QStringLiteral("ActiveState");

        QDBusReply<QVariant> reply = QDBusConnection::sessionBus().call(msg);
        return reply.isValid() && reply.value().toString() == QLatin1String("active");
    }
}

void Shutdown::logoutComplete()
{
    if (m_shutdownType == ShutdownTypeHalt || m_shutdownType == ShutdownTypeReboot) {
        inhibitLidSwitch();
    }

    runShutdownScripts();

    if (usingSystemdManagedSession()) {
        auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                                  QStringLiteral("/org/freedesktop/systemd1"),
                                                  QStringLiteral("org.freedesktop.systemd1.Manager"),
                                                  QStringLiteral("StopUnit"));
        msg << QStringLiteral("graphical-session.target") << QStringLiteral("fail");
        QDBusConnection::sessionBus().call(msg);
    } else {
        auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.ksmserver"),
                                                  QStringLiteral("/MainApplication"),
                                                  QStringLiteral("org.qtproject.Qt.QCoreApplication"),
                                                  QStringLiteral("quit"));
        QDBusConnection::sessionBus().call(msg);

        OrgKdeKWinSessionInterface kwinInterface(QStringLiteral("org.kde.KWin"), QStringLiteral("/Session"), QDBusConnection::sessionBus());
        QDBusPendingReply<> reply = kwinInterface.quit();
        reply.waitForFinished();
    }

    if (m_shutdownType == ShutdownTypeHalt) {
        if (!SessionBackend::self()->shutdown()) {
            powerActionFailed();
        }
    } else if (m_shutdownType == ShutdownTypeReboot) {
        if (!SessionBackend::self()->reboot()) {
            powerActionFailed();
        }
    } else { // logout
        qApp->quit();
    }
}

void Shutdown::inhibitLidSwitch()
{
    // Stopping the session also stops PowerDevil, which handles the lid switch while the session runs.
    // From then on logind applies its own HandleLidSwitch= (suspend by default), regardless of the
    // user's lid settings. Closing the lid now would suspend the system, and logind refuses to power
    // off or reboot while a suspend is in progress. Hold the lid switch until we exit.
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"),
                                              QStringLiteral("/org/freedesktop/login1"),
                                              QStringLiteral("org.freedesktop.login1.Manager"),
                                              QStringLiteral("Inhibit"));
    msg << QStringLiteral("handle-lid-switch") << QStringLiteral("Plasma") << QStringLiteral("Shutting down") << QStringLiteral("block");
    const QDBusReply<QDBusUnixFileDescriptor> reply = QDBusConnection::systemBus().call(msg);
    if (!reply.isValid()) {
        qCWarning(PLASMA_SESSION) << "Could not inhibit the lid switch:" << reply.error().name() << reply.error().message();
        return;
    }
    m_lidSwitchInhibitor = reply.value();
}

void Shutdown::powerActionFailed()
{
    // The session is already closed. startplasma waits for us to exit before it ends the session,
    // so staying around would leave the user with a black screen and no way back to the login screen.
    qCWarning(PLASMA_SESSION) << "Power action failed, ending the session";
    qApp->quit();
}

void Shutdown::runShutdownScripts()
{
    const QStringList shutdownFolders =
        QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, QStringLiteral("plasma-workspace/shutdown"), QStandardPaths::LocateDirectory);
    for (const QString &shutDownFolder : shutdownFolders) {
        QDir dir(shutDownFolder);

        const QStringList entries = dir.entryList(QDir::Files);
        for (const QString &file : entries) {
            // Don't execute backup files
            if (!file.endsWith(QLatin1Char('~')) && !file.endsWith(QLatin1String(".bak")) && (file[0] != QLatin1Char('%') || !file.endsWith(QLatin1Char('%')))
                && (file[0] != QLatin1Char('#') || !file.endsWith(QLatin1Char('#')))) {
                const QString fullPath = dir.absolutePath() + QLatin1Char('/') + file;

                qCDebug(PLASMA_SESSION) << "running shutdown script" << fullPath;
                QProcess::execute(fullPath, QStringList());
            }
        }
    }
}

#include "moc_shutdown.cpp"
