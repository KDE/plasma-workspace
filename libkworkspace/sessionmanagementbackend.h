/*
    SPDX-FileCopyrightText: 2019 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <KConfigWatcher>
#include <QObject>
#include <QVariant>

#include <functional>
#include <optional>

#include "kworkspace_export.h"
#include "loginddbustypes.h"
#include "sessionmanagement.h"

class OrgFreedesktopLogin1ManagerInterface;

struct ShutdownInhibition {
    bool inhibited = false;
    QList<ShutdownInhibitor> inhibitors;
};

/**
 * Performs direct system actions that could kill the session
 *
 * Semi-internal. Symbols exported, but not the header
 * To be used only by the daemon that performs logout (currently ksmserver)
 *
 * All other users should go via the public SessionManagement that prompts and logs out properly.
 */
class KWORKSPACE_EXPORT SessionBackend : public QObject
{
    Q_OBJECT
public:
    static SessionBackend *self();
    virtual SessionManagement::State state() const = 0;

    /**
     * Request a power off or reboot.
     * Returns false if the request was refused or could not be made.
     */
    virtual bool shutdown() = 0;
    virtual bool reboot() = 0;
    virtual void suspend() = 0;
    virtual void hybridSuspend() = 0;
    virtual void hibernate() = 0;
    virtual void suspendThenHibernate() = 0;

    virtual bool canShutdown() const = 0;
    virtual bool canReboot() const = 0;
    virtual bool canSuspend() const = 0;
    virtual bool canHybridSuspend() const = 0;
    virtual bool canHibernate() const = 0;
    virtual bool canSuspendThenHibernate() const = 0;

    virtual bool canSwitchUser() const;

    enum class PowerAction {
        PowerOff,
        Reboot,
    };

    virtual void checkInhibition(PowerAction action, QObject *context, const std::function<void(const ShutdownInhibition &)> &callback);

    virtual QList<ShutdownInhibitor> shutdownInhibitors() const;

    bool confirmLogout() const;

Q_SIGNALS:
    void stateChanged();
    void canShutdownChanged();
    void canRebootChanged();
    void canSuspendChanged();
    void canHybridSuspendChanged();
    void canHibernateChanged();
    void canSuspendThenHibernateChanged();
    void shutdownInhibitorsChanged();

    void aboutToSuspend();
    void resumingFromSuspend();

protected:
    SessionBackend();
    ~SessionBackend() override = default;

private:
    KConfigWatcher::Ptr m_kserverConfig;
};

/*
 * This class wraps both Logind and CK2
 * Abstraction for that is handled in OrgFreedesktopLogin1ManagerInterface
 */
class LogindSessionBackend : public SessionBackend
{
    Q_OBJECT
public:
    static bool exists();
    LogindSessionBackend();

    SessionManagement::State state() const override;
    bool shutdown() override;
    bool reboot() override;
    void suspend() override;
    void hybridSuspend() override;
    void hibernate() override;
    void suspendThenHibernate() override;
    bool canShutdown() const override;
    bool canReboot() const override;
    bool canSuspend() const override;
    bool canHybridSuspend() const override;
    bool canHibernate() const override;
    bool canSuspendThenHibernate() const override;
    bool canSwitchUser() const override;
    void checkInhibition(PowerAction action, QObject *context, const std::function<void(const ShutdownInhibition &)> &callback) override;
    QList<ShutdownInhibitor> shutdownInhibitors() const override;

private Q_SLOTS:
    void onLogin1PropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void updateShutdownInhibitors();
    void markReadyIfLoaded();
    void queryBlockLocksApplyToOwner(QObject *context, const std::function<void(bool)> &callback);

private:
    OrgFreedesktopLogin1ManagerInterface *m_login1;
    QList<ShutdownInhibitor> m_shutdownInhibitors;
    quint64 m_shutdownInhibitorsGeneration = 0;
    std::optional<bool> m_blockLocksApplyToOwner;
    SessionManagement::State m_state = SessionManagement::State::Loading;
    bool m_canShutdown = false;
    bool m_canReboot = false;
    bool m_canSuspend = false;
    bool m_canHybridSuspend = false;
    bool m_canHibernate = false;
    bool m_canSuspendThenHibernate = false;
    uint m_pendingJobs = 0;
    bool m_shutdownInhibitorsLoaded = false;
};

class DummySessionBackend : public SessionBackend
{
    Q_OBJECT
public:
    DummySessionBackend();

    SessionManagement::State state() const override
    {
        return SessionManagement::State::Error;
    }
    bool shutdown() override
    {
        return false;
    }
    bool reboot() override
    {
        return false;
    }
    void suspend() override
    {
    }
    void hybridSuspend() override
    {
    }
    void hibernate() override
    {
    }
    void suspendThenHibernate() override
    {
    }
    bool canShutdown() const override
    {
        return false;
    }
    bool canReboot() const override
    {
        return false;
    }
    bool canSuspend() const override
    {
        return false;
    }
    bool canHybridSuspend() const override
    {
        return false;
    }
    bool canHibernate() const override
    {
        return false;
    }
    bool canSuspendThenHibernate() const override
    {
        return false;
    }
};

class TestSessionBackend : public SessionBackend
{
    Q_OBJECT
public:
    TestSessionBackend();

    SessionManagement::State state() const override
    {
        return SessionManagement::State::Ready;
    }
    bool shutdown() override;
    bool reboot() override;
    void suspend() override;
    void hybridSuspend() override;
    void hibernate() override;
    void suspendThenHibernate() override;

    bool canShutdown() const override
    {
        return true;
    }
    bool canReboot() const override
    {
        return true;
    }
    bool canSuspend() const override
    {
        return true;
    }
    bool canHybridSuspend() const override
    {
        return true;
    }
    bool canHibernate() const override
    {
        return true;
    }
    bool canSuspendThenHibernate() const override
    {
        return true;
    }
};
