/*
    SPDX-FileCopyrightText: 2019 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "sessionmanagementbackend.h"

#include <QDebug>
#include <QMutex>
#include <QMutexLocker>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QRegularExpression>
#include <QTimer>

#include <KConfigGroup>
#include <algorithm>
#include <iostream>
#include <iterator>
#include <memory>

#include <unistd.h>

#include "login1_manager_interface.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

static SessionBackend *s_backend = nullptr;

namespace
{
enum class CanReply {
    Yes,
    Challenge,
    No,
    NotApplicable,
    InhibitorBlocked,
};

CanReply parseCanReply(const QString &reply)
{
    if (reply == u"yes") {
        return CanReply::Yes;
    }
    if (reply == u"challenge") {
        return CanReply::Challenge;
    }
    if (reply == u"na") {
        return CanReply::NotApplicable;
    }
    if (reply == u"inhibited" || reply == u"inhibitor-blocked" || reply == u"challenge-inhibitor-blocked") {
        return CanReply::InhibitorBlocked;
    }
    return CanReply::No;
}

bool isShutdownLock(const Inhibitor &inhibitor)
{
    return inhibitor.what.split(u':').contains(u"shutdown");
}

bool isOwnBlockLock(const Inhibitor &inhibitor, uint uid)
{
    return isShutdownLock(inhibitor) && inhibitor.mode == u"block" && inhibitor.userId == uid;
}

InhibitorList blockingShutdownInhibitors(const InhibitorList &inhibitors, uint uid, bool blockLocksApplyToOwner)
{
    InhibitorList result;
    std::ranges::copy_if(inhibitors, std::back_inserter(result), [uid, blockLocksApplyToOwner](const Inhibitor &inhibitor) {
        if (!isShutdownLock(inhibitor)) {
            return false;
        }
        if (inhibitor.userId == uid) {
            return blockLocksApplyToOwner && inhibitor.mode == u"block";
        }
        return inhibitor.mode == u"block" || inhibitor.mode == u"block-weak";
    });
    return result;
}

QList<ShutdownInhibitor> toShutdownInhibitors(const InhibitorList &inhibitors)
{
    QList<ShutdownInhibitor> result;
    result.reserve(inhibitors.size());
    for (const Inhibitor &inhibitor : inhibitors) {
        result.append({.who = inhibitor.who, .why = inhibitor.why});
    }
    return result;
}

void warnOnError(const QDBusPendingCall &call, const char *what)
{
    if (call.isError()) {
        qWarning() << what << call.error().name() << call.error().message();
    }
}
} // namespace

SessionBackend *SessionBackend::self()
{
    static QMutex mutex;
    QMutexLocker lock(&mutex);

    if (s_backend) {
        return s_backend;
    }

    if (qEnvironmentVariableIntValue("PLASMA_SESSION_GUI_TEST")) {
        s_backend = new TestSessionBackend();
    } else if (LogindSessionBackend::exists()) {
        s_backend = new LogindSessionBackend();
    } else {
        s_backend = new DummySessionBackend();
    }

    return s_backend;
}

SessionBackend::SessionBackend()
    : m_kserverConfig(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("ksmserverrc"))))
{
}

bool SessionBackend::confirmLogout() const
{
    return m_kserverConfig->config()->group(QStringLiteral("General")).readEntry("confirmLogout", true);
}

bool SessionBackend::canSwitchUser() const
{
    return false;
}

void SessionBackend::checkInhibition(PowerAction, QObject *context, const std::function<void(const ShutdownInhibition &)> &callback)
{
    QMetaObject::invokeMethod(
        context,
        [callback]() {
            callback({});
        },
        Qt::QueuedConnection);
}

QList<ShutdownInhibitor> SessionBackend::shutdownInhibitors() const
{
    return {};
}

DummySessionBackend::DummySessionBackend()
{
    qCritical() << "Could not load a session backend. Session management operations such as shutdown will not be operational. This is a setup issue.";
}

TestSessionBackend::TestSessionBackend()
{
    qWarning() << "This backend is intended for gui autotesting only, it will not be operational";
}

bool TestSessionBackend::shutdown()
{
    std::cout << "shutdown" << std::endl;
    return true;
}

bool TestSessionBackend::reboot()
{
    std::cout << "reboot" << std::endl;
    return true;
}

void TestSessionBackend::suspend()
{
    std::cout << "suspend" << std::endl;
}

void TestSessionBackend::hybridSuspend()
{
    std::cout << "hybridSuspend" << std::endl;
}

void TestSessionBackend::hibernate()
{
    std::cout << "hibernate" << std::endl;
}

void TestSessionBackend::suspendThenHibernate()
{
    std::cout << "suspendThenHibernate" << std::endl;
}

/*********************************************************************************/

LogindSessionBackend::LogindSessionBackend()
{
    m_login1 = new OrgFreedesktopLogin1ManagerInterface(QStringLiteral("org.freedesktop.login1"),
                                                        QStringLiteral("/org/freedesktop/login1"),
                                                        QDBusConnection::systemBus(),
                                                        this);

    auto propLoaded = [this](QDBusPendingCallWatcher *watcher, bool *argToUpdate) {
        watcher->deleteLater();
        m_pendingJobs--;
        QDBusPendingReply<QString> reply = *watcher;
        const CanReply value = reply.isError() ? CanReply::No : parseCanReply(reply.value());
        *argToUpdate = value == CanReply::Yes || value == CanReply::Challenge || value == CanReply::InhibitorBlocked;
        markReadyIfLoaded();
    };

    m_pendingJobs = 6;
    {
        auto watcher = new QDBusPendingCallWatcher(m_login1->CanPowerOff(), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, std::bind(propLoaded, std::placeholders::_1, &m_canShutdown));
    }
    {
        auto watcher = new QDBusPendingCallWatcher(m_login1->CanReboot(), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, std::bind(propLoaded, std::placeholders::_1, &m_canReboot));
    }
    {
        auto watcher = new QDBusPendingCallWatcher(m_login1->CanSuspend(), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, std::bind(propLoaded, std::placeholders::_1, &m_canSuspend));
    }
    {
        auto watcher = new QDBusPendingCallWatcher(m_login1->CanHybridSleep(), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, std::bind(propLoaded, std::placeholders::_1, &m_canHybridSuspend));
    }
    {
        auto watcher = new QDBusPendingCallWatcher(m_login1->CanHibernate(), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, std::bind(propLoaded, std::placeholders::_1, &m_canHibernate));
    }
    {
        auto watcher = new QDBusPendingCallWatcher(m_login1->CanSuspendThenHibernate(), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, std::bind(propLoaded, std::placeholders::_1, &m_canSuspendThenHibernate));
    }

    connect(m_login1, &OrgFreedesktopLogin1ManagerInterface::PrepareForSleep, this, [this](bool sleeping) {
        if (sleeping) {
            Q_EMIT aboutToSuspend();
        } else {
            Q_EMIT resumingFromSuspend();
        }
    });

    qDBusRegisterMetaType<Inhibitor>();
    qDBusRegisterMetaType<InhibitorList>();

    QDBusConnection::systemBus().connect(m_login1->service(),
                                         m_login1->path(),
                                         QStringLiteral("org.freedesktop.DBus.Properties"),
                                         QStringLiteral("PropertiesChanged"),
                                         this,
                                         SLOT(onLogin1PropertiesChanged(QString, QVariantMap, QStringList)));
    updateShutdownInhibitors();
    QTimer::singleShot(500ms, this, [this]() {
        if (!m_shutdownInhibitorsLoaded) {
            qWarning() << "Timed out waiting for the initial shutdown inhibitor check";
            m_shutdownInhibitorsLoaded = true;
            markReadyIfLoaded();
        }
    });
}

void LogindSessionBackend::markReadyIfLoaded()
{
    if (m_state == SessionManagement::State::Ready || m_pendingJobs > 0 || !m_shutdownInhibitorsLoaded) {
        return;
    }
    m_state = SessionManagement::State::Ready;
    Q_EMIT stateChanged();
    Q_EMIT canShutdownChanged();
    Q_EMIT canRebootChanged();
    Q_EMIT canSuspendChanged();
    Q_EMIT canHibernateChanged();
    Q_EMIT canSuspendThenHibernateChanged();
}

void LogindSessionBackend::onLogin1PropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
{
    if (interface != m_login1->interface()) {
        return;
    }
    for (const QString &property : {u"BlockInhibited"_s, u"BlockWeakInhibited"_s}) {
        if (changed.contains(property) || invalidated.contains(property)) {
            updateShutdownInhibitors();
            return;
        }
    }
}

// Before systemd 257, logind ignores "block" inhibitors held by the user requesting the shutdown.
// Since 257 they block their owner too, and "block-weak" keeps the old behavior.
void LogindSessionBackend::queryBlockLocksApplyToOwner(QObject *context, const std::function<void(bool)> &callback)
{
    if (m_blockLocksApplyToOwner.has_value()) {
        callback(*m_blockLocksApplyToOwner);
        return;
    }

    QDBusMessage message =
        QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    message << u"org.freedesktop.systemd1.Manager"_s << u"Version"_s;
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), context);
    connect(watcher, &QDBusPendingCallWatcher::finished, context, [this, callback](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        warnOnError(reply, "Failed to query the systemd version");
        static const QRegularExpression majorVersionExpr(u"^(\\d+)"_s);
        const QRegularExpressionMatch match = majorVersionExpr.match(reply.isError() ? QString() : reply.value().variant().toString());
        m_blockLocksApplyToOwner = match.hasMatch() && match.captured(1).toInt() >= 257;
        callback(*m_blockLocksApplyToOwner);
    });
}

void LogindSessionBackend::checkInhibition(PowerAction action, QObject *context, const std::function<void(const ShutdownInhibition &)> &callback)
{
    auto watcher = new QDBusPendingCallWatcher(action == PowerAction::Reboot ? m_login1->CanReboot() : m_login1->CanPowerOff(), context);
    connect(watcher, &QDBusPendingCallWatcher::finished, context, [this, context, callback](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<QString> canReply = *watcher;
        warnOnError(canReply, "Failed to check whether the power action is allowed");
        if (canReply.isError()) {
            callback({});
            return;
        }

        const CanReply value = parseCanReply(canReply.value());
        if (value == CanReply::Yes || value == CanReply::NotApplicable) {
            callback({});
            return;
        }

        const bool blocked = value == CanReply::InhibitorBlocked;
        auto listWatcher = new QDBusPendingCallWatcher(m_login1->ListInhibitors(), context);
        connect(listWatcher, &QDBusPendingCallWatcher::finished, context, [this, context, blocked, callback](QDBusPendingCallWatcher *listWatcher) {
            listWatcher->deleteLater();
            const QDBusPendingReply<InhibitorList> listReply = *listWatcher;
            warnOnError(listReply, "Failed to list inhibitors");
            if (listReply.isError()) {
                callback({.inhibited = blocked});
                return;
            }

            const InhibitorList allInhibitors = listReply.value();
            const uint uid = getuid();
            auto finish = [callback, blocked, allInhibitors, uid](bool blockLocksApplyToOwner) {
                const InhibitorList inhibitors = blockingShutdownInhibitors(allInhibitors, uid, blockLocksApplyToOwner);
                callback({.inhibited = blocked || !inhibitors.isEmpty(), .inhibitors = toShutdownInhibitors(inhibitors)});
            };

            if (blocked) {
                finish(true);
            } else if (std::ranges::any_of(allInhibitors, [uid](const Inhibitor &inhibitor) {
                           return isOwnBlockLock(inhibitor, uid);
                       })) {
                queryBlockLocksApplyToOwner(context, finish);
            } else {
                finish(false);
            }
        });
    });
}

void LogindSessionBackend::updateShutdownInhibitors()
{
    const quint64 generation = ++m_shutdownInhibitorsGeneration;
    auto results = std::make_shared<QList<ShutdownInhibition>>();
    auto collect = [this, generation, results](const ShutdownInhibition &inhibition) {
        results->append(inhibition);
        if (results->size() < 2 || generation != m_shutdownInhibitorsGeneration) {
            return;
        }

        const auto inhibited = std::ranges::find(*results, true, &ShutdownInhibition::inhibited);
        const QList<ShutdownInhibitor> inhibitors = inhibited == results->cend() ? QList<ShutdownInhibitor>() : inhibited->inhibitors;
        if (m_shutdownInhibitors != inhibitors) {
            m_shutdownInhibitors = inhibitors;
            Q_EMIT shutdownInhibitorsChanged();
        }
        if (!m_shutdownInhibitorsLoaded) {
            m_shutdownInhibitorsLoaded = true;
            markReadyIfLoaded();
        }
    };
    checkInhibition(PowerAction::PowerOff, this, collect);
    checkInhibition(PowerAction::Reboot, this, collect);
}

QList<ShutdownInhibitor> LogindSessionBackend::shutdownInhibitors() const
{
    return m_shutdownInhibitors;
}

SessionManagement::State LogindSessionBackend::state() const
{
    return m_state;
}

bool LogindSessionBackend::shutdown()
{
    // logind will confirm credentials with the caller, if the app quits after sending this
    // this may fail
    QDBusPendingCall call = m_login1->PowerOff(true);
    call.waitForFinished();
    warnOnError(call, "Failed to power off");
    return !call.isError();
}

bool LogindSessionBackend::reboot()
{
    QDBusPendingCall call = m_login1->Reboot(true);
    call.waitForFinished();
    warnOnError(call, "Failed to reboot");
    return !call.isError();
}

void LogindSessionBackend::suspend()
{
    // these need to be synchronous as well - ksmserver-logout-greeter specifically calls these
    // and will quit immediately after
    m_login1->Suspend(true).waitForFinished();
}

void LogindSessionBackend::hybridSuspend()
{
    m_login1->HybridSleep(true).waitForFinished();
}

void LogindSessionBackend::hibernate()
{
    m_login1->Hibernate(true).waitForFinished();
}

void LogindSessionBackend::suspendThenHibernate()
{
    m_login1->SuspendThenHibernate(true).waitForFinished();
}

bool LogindSessionBackend::canShutdown() const
{
    return m_canShutdown;
}

bool LogindSessionBackend::canReboot() const
{
    return m_canReboot;
}

bool LogindSessionBackend::canSuspend() const
{
    return m_canSuspend;
}

bool LogindSessionBackend::canHybridSuspend() const
{
    return m_canHybridSuspend;
}

bool LogindSessionBackend::canHibernate() const
{
    return m_canHibernate;
}

bool LogindSessionBackend::canSuspendThenHibernate() const
{
    return m_canSuspendThenHibernate;
}

bool LogindSessionBackend::canSwitchUser() const
{
    return true;
}

#include "moc_sessionmanagementbackend.cpp"
