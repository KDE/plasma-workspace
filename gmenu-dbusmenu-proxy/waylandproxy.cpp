/*
    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "window.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QHash>
#include <algorithm>
#include <cstdlib>

using namespace Qt::StringLiterals;

class WaylandProxy : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.GMenuDBusMenuProxy")

public:
    WaylandProxy()
    {
        m_watcher.setConnection(QDBusConnection::sessionBus());
        m_watcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &service) {
            for (const QString &path : m_exports.keys()) {
                const auto &entry = m_exports[path];
                if (entry.caller == service || entry.menu->serviceName() == service) {
                    remove(path);
                }
            }
        });
    }

public Q_SLOTS:
    QDBusObjectPath Convert(const QString &source,
                            const QDBusObjectPath &menubar,
                            const QDBusObjectPath &appActions,
                            const QDBusObjectPath &windowActions,
                            QString &owner)
    {
        const QString caller = message().service();
        auto bus = QDBusConnection::sessionBus();
        if (bus.interface()->serviceOwner(u"org.kde.KWin"_s).value() != caller) {
            sendErrorReply(QDBusError::AccessDenied, u"Only KWin can register a Wayland menu"_s);
            return {};
        }
        if (!source.startsWith(u':') || menubar.path() == u"/") {
            sendErrorReply(QDBusError::InvalidArgs, u"A unique source and a menubar path are required"_s);
            return {};
        }
        m_watcher.addWatchedService(source);
        if (!bus.interface()->isServiceRegistered(source).value()) {
            removeUnusedWatch(source);
            sendErrorReply(u"org.freedesktop.DBus.Error.NameHasNoOwner"_s, u"The GTK menu owner disconnected"_s);
            return {};
        }
        auto menu = new Window(source);
        menu->setParent(this);
        menu->setMenuBarObjectPath(menubar.path());
        if (appActions.path() != u"/") {
            menu->setApplicationObjectPath(appActions.path());
        }
        if (windowActions.path() != u"/") {
            menu->setWindowObjectPath(windowActions.path());
        }
        if (!menu->registerDBusObject()) {
            delete menu;
            removeUnusedWatch(source);
            sendErrorReply(QDBusError::Failed, u"Could not export menu"_s);
            return {};
        }
        const QString path = menu->proxyObjectPath();
        m_exports.insert(path, {caller, menu});
        m_watcher.addWatchedService(caller);
        menu->init();
        owner = bus.baseService();
        return QDBusObjectPath(path);
    }

    void Release(const QDBusObjectPath &path)
    {
        const auto entry = m_exports.constFind(path.path());
        if (entry != m_exports.cend() && entry->caller == message().service()) {
            remove(path.path());
        }
    }

private:
    struct Export {
        QString caller;
        Window *menu;
    };

    void remove(const QString &path)
    {
        const Export entry = m_exports.take(path);
        const QString source = entry.menu->serviceName();
        delete entry.menu;
        removeUnusedWatch(source);
        removeUnusedWatch(entry.caller);
    }

    void removeUnusedWatch(const QString &service)
    {
        if (std::none_of(m_exports.cbegin(), m_exports.cend(), [&service](const Export &entry) {
                return entry.caller == service || entry.menu->serviceName() == service;
            })) {
            m_watcher.removeWatchedService(service);
        }
    }

    QHash<QString, Export> m_exports;
    QDBusServiceWatcher m_watcher;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    WaylandProxy proxy;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(u"/GMenuDBusMenuProxy"_s, &proxy, QDBusConnection::ExportAllSlots)
        || !bus.registerService(u"org.kde.GMenuDBusMenuProxy"_s)) {
        return EXIT_FAILURE;
    }
    return app.exec();
}

#include "waylandproxy.moc"
