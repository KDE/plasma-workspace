/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2013 Martin Klapetek <mklapetek(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDebug>
#include <QFile>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QSet>

#include <KConfigGroup>
#include <KConfigLoader>
#include <KConfigPropertyMap>
#include <KLocalizedQmlContext>
#include <KPackage/PackageLoader>
#include <PlasmaActivities/Consumer>
#include <PlasmaQuick/PlasmaQuick>

#include <outputorderwatcher.h>

#include <config-workspace.h>

#include <algorithm>

#include "wallpaperadaptor.h"
#include "wallpaperapp.h"
#include "wallpaperwindow.h"

#include "debug.h"

#if 1 // TODO SYSTEMD_FOUND
#include <systemd/sd-daemon.h>
#endif

using namespace Qt::StringLiterals;

namespace
{
QString defaultShell()
{
    KSharedConfig::Ptr startupConf = KSharedConfig::openConfig(u"plasmashellrc"_s);
    KConfigGroup startupConfGroup(startupConf, u"Shell"_s);
    const QString defaultValue = qEnvironmentVariable("PLASMA_DEFAULT_SHELL", u"org.kde.plasma.desktop"_s);
    const QString value = startupConfGroup.readEntry(u"ShellPackage"_s, defaultValue);
    return value.isEmpty() ? defaultValue : value;
}

QString defaultWallpaperPlugIn()
{
    return u"org.kde.image"_s;
}

} // namespace

WallpaperApp::WallpaperApp(int &argc, char **argv)
    : QGuiApplication(argc, argv)
    , m_outputOrderWatcher(std::make_unique<OutputOrderWatcher>(this))
    , m_activityConsumer(new KActivities::Consumer(this))
    , m_engine(PlasmaQuick::globalEngine())
{
    setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;

    QCommandLineOption outputOption({u"o"_s, u"output"_s}, u"Output name (e.g. eDP-1, if not specified all outputs are used)"_s, u"output"_s);
    parser.addOption(outputOption);

    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(*this);

    m_output = parser.value(outputOption);

    // TODO --login for plasma-login
    // TODO --preview (with config streamed in throguh stdin?) for wallpaper preview

    QDBusConnection::sessionBus().interface()->registerService(QStringLiteral("org.kde.PlasmaLoading"),
                                                               QDBusConnectionInterface::ServiceQueueOptions::ReplaceExistingService);

    KLocalization::setupLocalizedContext(m_engine.get());

    m_config = KSharedConfig::openConfig(QStringLiteral("plasma-%1-appletsrc").arg(defaultShell()), KConfig::SimpleConfig);

    m_configWatcher = KConfigWatcher::create(m_config);
    connect(m_configWatcher.data(), &KConfigWatcher::configChanged, this, &WallpaperApp::onConfigChanged);

    m_configReloadTimer.setSingleShot(true);
    m_configReloadTimer.setInterval(50);
    connect(&m_configReloadTimer, &QTimer::timeout, this, &WallpaperApp::reloadConfig);

    connect(m_activityConsumer, &KActivities::Consumer::currentActivityChanged, this, &WallpaperApp::applyConfiguration);
    connect(m_activityConsumer, &KActivities::Consumer::serviceStatusChanged, this, &WallpaperApp::activitiesStatusChanged);
    connect(m_activityConsumer, &KActivities::Consumer::activityAdded, this, &WallpaperApp::updateScreens);
    connect(m_activityConsumer, &KActivities::Consumer::activityRemoved, this, &WallpaperApp::updateScreens);

    connect(m_outputOrderWatcher.get(), &OutputOrderWatcher::outputOrderChanged, this, &WallpaperApp::updateScreens);
    connect(qApp, &QGuiApplication::screenAdded, this, &WallpaperApp::updateScreens);
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        delete m_adaptors.take(screen);
    });

    // PlasmaShell emits this when it changes wallpaper plugin/settings via DBus.
    // This is more robust than relying only on KConfigWatcher+Notify.
    QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.plasmashell"),
                                          QStringLiteral("/PlasmaShell"),
                                          QStringLiteral("org.kde.PlasmaShell"),
                                          QStringLiteral("wallpaperChanged"),
                                          this,
                                          SLOT(onWallpaperChanged(uint)));

    updateScreens();

    QDBusConnection::sessionBus().registerService(u"org.kde.plasma.wallpaper"_s);
}

WallpaperApp::~WallpaperApp() = default;

void WallpaperApp::activitiesStatusChanged()
{
    if (m_activityConsumer->serviceStatus() == KActivities::Consumer::Unknown) {
        return;
    }

    disconnect(m_activityConsumer, &KActivities::Consumer::serviceStatusChanged, this, &WallpaperApp::activitiesStatusChanged);
    // Gives us a default wallpaper on error, is that what we want? Better than black screen, right?
    updateScreens();
}

void WallpaperApp::updateScreens()
{
    if (m_activityConsumer->serviceStatus() == KActivities::Consumer::Unknown) {
        return;
    }

    QList<QScreen *> screens = qApp->screens();
    // Ignore the placeholder screen Qt adds when there are no outputs.
    screens.removeIf([](QScreen *screen) {
        return screen->name().isEmpty();
    });

    const QStringList outputOrder = m_outputOrderWatcher->outputOrder();

    QSet<QString> screenNames;
    for (const QScreen *screen : std::as_const(screens)) {
        screenNames.insert(screen->name());
    }

    // ScreenPool only processes the order once all screens are known to both Qt and the compositor
    if (screenNames != QSet<QString>(outputOrder.cbegin(), outputOrder.cend())) {
        return;
    }

    QHash<QString, uint> order;
    order.reserve(outputOrder.count());
    for (uint i = 0; i < outputOrder.count(); ++i) {
        order.insert(outputOrder.at(i), i);
    }

    std::sort(screens.begin(), screens.end(), [&order](const QScreen *a, const QScreen *b) {
        return order.value(a->name()) < order.value(b->name());
    });

    m_screens = screens;

    for (auto it = m_windows.begin(); it != m_windows.end();) {
        if (!m_screens.contains(it.key())) {
            m_screenIds.remove(it.key());
            discardWindow(it.value());
            it = m_windows.erase(it);
        } else {
            ++it;
        }
    }

    applyConfiguration();

    if (!m_initialScreensCreated) {
        notifyReady();
        m_initialScreensCreated = true;
    }
}

void WallpaperApp::notifyReady()
{
#if 1 // TODO SYSTEMD_FOUND
    sd_notify(0, "READY=1");
#endif
    QDBusConnection::sessionBus().unregisterService(QStringLiteral("org.kde.PlasmaLoading"));
}

void WallpaperApp::scheduleConfigReload()
{
    m_configReloadTimer.start();
}

void WallpaperApp::reloadConfig()
{
    // KConfigWatcher reparses the file for its own notifications, but the
    // wallpaperChanged DBus signal can arrive before that notification (or
    // without it at all), so always read fresh values here.
    m_config->reparseConfiguration();
    applyConfiguration();
}

void WallpaperApp::applyConfiguration()
{
    const WallpaperEntry defaultEntry{
        QString(),
        defaultWallpaperPlugIn(),
    };

    for (uint screenId = 0; screenId < m_screens.size(); ++screenId) {
        QScreen *screen = m_screens.at(screenId);

        if (!m_output.isEmpty() && screen->name() != m_output) {
            continue;
        }

        auto entry = wallpaperEntryForScreen(screenId);
        m_screenIds.insert(screen, screenId);

        WallpaperWindow *window = m_windows.value(screen);

        if (!entry) {
            qCInfo(WALLPAPER_APP) << "No config for screen" << screen << "on" << screen->name() << "(yet), using default";
            // No entry (yet), use default.
            entry = defaultEntry;
        }

        if (!window || window->pluginId() != entry->plugin || window->containmentId() != entry->containmentId) {
            // A different plugin means a different QML source, so we might as well
            // create a new window and have KWin do a transition.
            // Activity switch could reuse the QML but for now let's only change config on the existing windows and nothing else.
            if (window) {
                qCDebug(WALLPAPER_APP) << "Replacing wallpaper on" << screen->name();
            }
            replaceWindow(screen, *entry);
            window = m_windows.value(screen);
        } else {
            updateWindowConfiguration(window, *entry);
        }

        auto *adaptor = m_adaptors.value(screen);
        if (!adaptor) {
            QString objectPath = screen->name();
            // TODO sanitize
            objectPath.replace('-'_L1, '_'_L1);
            objectPath.prepend(QStringLiteral("/org/kde/plasma/wallpaper/views/"));
            adaptor = new WallpaperAdaptor(objectPath);
            m_adaptors.insert(screen, adaptor);
        }

        adaptor->handleWallpaperItem(window->wallpaperItem());

        if (window && !window->isVisible()) {
            window->show();
        }
    }
}

void WallpaperApp::onConfigChanged(const KConfigGroup &group, const QByteArrayList &names)
{
    QStringList parts;
    for (KConfigGroup current = group; current.isValid() && current.name() != QLatin1String("<default>"); current = current.parent()) {
        parts.prepend(current.name());
    }

    const QString path = parts.join('/'_L1);
    if (!path.startsWith("Containments/"_L1)) {
        return;
    }

    // ewww......
    const bool relevant = path.contains("/Wallpaper"_L1) //
        || names.contains("wallpaperplugin"_ba) //
        || names.contains("activityId"_ba) //
        || names.contains("lastScreen"_ba);

    if (relevant) {
        scheduleConfigReload();
    }
}

void WallpaperApp::onWallpaperChanged(uint screenIdx)
{
    Q_UNUSED(screenIdx);
    scheduleConfigReload();
}

std::optional<WallpaperApp::WallpaperEntry> WallpaperApp::wallpaperEntryForScreen(uint screenId) const
{
    KConfigGroup containments(m_config, QStringLiteral("Containments"));

    const auto makeEntry = [](const KConfigGroup &containment, const QString &containmentId) {
        QString plugin = containment.readEntry(QStringLiteral("wallpaperplugin"), defaultWallpaperPlugIn());
        if (plugin.isEmpty()) {
            plugin = defaultWallpaperPlugIn();
        }

        WallpaperEntry entry;
        entry.containmentId = containmentId;
        entry.plugin = plugin;
        return entry;
    };

    const auto containmentGroups = containments.groupList();
    for (const QString &containmentId : containmentGroups) {
        if (containmentId.toInt() <= 0) {
            continue;
        }

        const KConfigGroup containment = containments.group(containmentId);

        // Only desktop containments have a wallpaper.
        if (containment.readEntry(QStringLiteral("location"), 0) != 0) {
            continue;
        }

        if (containment.readEntry(QStringLiteral("lastScreen"), -1) != int(screenId)) {
            continue;
        }

        // TODO can "activityId" be empty?
        const QString containmentActivity = containment.readEntry(QStringLiteral("activityId"), QString());

        // TODO what about activity service broken/not there? But we should never get here in the first place.
        // I think plasmashell just bails out?
        if (containmentActivity == m_activityConsumer->currentActivity()) {
            return makeEntry(containment, containmentId);
        }
    }
    return std::nullopt;
}

WallpaperWindow *WallpaperApp::createWindowForScreen(QScreen *screen)
{
    auto *window = new WallpaperWindow(screen, m_engine.get());
    window->QObject::setParent(this);

    // TODO Layershell should handle that?
    /*connect(screen, &QScreen::geometryChanged, window, [window, screen]() {
        window->setGeometry(screen->geometry());
    });*/
    // TODO Needed so the initial size is correct? what about configure/dpr?
    window->setGeometry(screen->geometry());

    connect(qApp, &QGuiApplication::screenRemoved, window, [this, window, screen](QScreen *screenRemoved) {
        if (screenRemoved != screen) {
            return;
        }
        if (m_windows.value(screen) == window) {
            m_screenIds.remove(screen);
            m_windows.remove(screen);
        }
        window->deleteLater();
    });

    window->setResizeMode(QQuickView::SizeRootObjectToView);

    return window;
}

KConfigPropertyMap *WallpaperApp::createWallpaperConfig(WallpaperWindow *window, const WallpaperEntry &entry)
{
    KPackage::Package wallpaperPackage = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/Wallpaper"));
    wallpaperPackage.setDefaultPackageRoot(QStringLiteral(PLASMA_RELATIVE_DATA_INSTALL_DIR "/wallpapers"));
    wallpaperPackage.setPath(entry.plugin);
    if (!wallpaperPackage.isValid()) {
        qWarning() << "Error loading wallpaper package" << entry.plugin;
        return nullptr;
    }

    const QString xmlPath = wallpaperPackage.filePath(QByteArrayLiteral("config"), QStringLiteral("main.xml"));

    KConfigGroup containments(m_config, QStringLiteral("Containments"));
    const KConfigGroup cfg = containments.group(entry.containmentId).group(QStringLiteral("Wallpaper")).group(entry.plugin);

    KConfigLoader *configLoader;
    if (xmlPath.isEmpty()) {
        configLoader = new KConfigLoader(cfg, nullptr, window);
    } else {
        QFile file(xmlPath);
        configLoader = new KConfigLoader(cfg, &file, window);
    }

    auto *wallpaperConfig = new KConfigPropertyMap(configLoader, window);
    wallpaperConfig->setNotify(true);
    // Keep the loader (and thereby its config) alive exactly as long as the map.
    configLoader->setParent(wallpaperConfig);

    return wallpaperConfig;
}

bool WallpaperApp::setupWallpaperPlugin(WallpaperWindow *window, const WallpaperEntry &entry)
{
    KPackage::Package wallpaperPackage = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/Wallpaper"));
    wallpaperPackage.setDefaultPackageRoot(QStringLiteral(PLASMA_RELATIVE_DATA_INSTALL_DIR "/wallpapers"));
    wallpaperPackage.setPath(entry.plugin);
    if (!wallpaperPackage.isValid()) {
        qWarning() << "Error loading wallpaper package" << entry.plugin;
        return false;
    }

    KConfigPropertyMap *wallpaperConfig = createWallpaperConfig(window, entry);
    if (!wallpaperConfig) {
        return false;
    }

    const QUrl sourceUrl = QUrl::fromLocalFile(wallpaperPackage.filePath("mainscript"));

    auto *component = new QQmlComponent(window->engine(), sourceUrl, window);
    if (component->isError()) {
        qWarning() << "Failed to load wallpaper component:" << component->errors();
        return false;
    }

    auto wallpaperContainer = window->contentItem();

    const QVariantMap properties = {{QStringLiteral("configuration"), QVariant::fromValue(wallpaperConfig)},
                                    {QStringLiteral("pluginName"), entry.plugin},
                                    {QStringLiteral("width"), wallpaperContainer->width()},
                                    {QStringLiteral("height"), wallpaperContainer->height()}};
    QObject *wallpaperObject = component->createWithInitialProperties(properties, window->rootContext());
    auto wallpaperItem = qobject_cast<QQuickItem *>(wallpaperObject);
    if (!wallpaperItem) {
        qWarning() << "Failed to create wallpaper root object:" << component->errors();
        return false;
    }

    wallpaperItem->setParentItem(wallpaperContainer);
    // TODO anchors.fill?
    wallpaperItem->setSize(QSizeF{wallpaperContainer->width(), wallpaperContainer->height()});
    connect(wallpaperContainer, &QQuickItem::widthChanged, wallpaperItem, [wallpaperContainer, wallpaperItem]() {
        wallpaperItem->setWidth(wallpaperContainer->width());
    });
    connect(wallpaperContainer, &QQuickItem::heightChanged, wallpaperItem, [wallpaperContainer, wallpaperItem]() {
        wallpaperItem->setHeight(wallpaperContainer->height());
    });

    window->setup(wallpaperItem, wallpaperConfig, entry.containmentId, entry.plugin);
    return true;
}

void WallpaperApp::updateWindowConfiguration(WallpaperWindow *window, const WallpaperEntry &entry)
{
    KConfigPropertyMap *wallpaperConfig = createWallpaperConfig(window, entry);
    if (!wallpaperConfig) {
        return;
    }

    window->updateConfig(wallpaperConfig);
}

void WallpaperApp::replaceWindow(QScreen *screen, const WallpaperEntry &entry)
{
    WallpaperWindow *oldWindow = m_windows.value(screen);

    auto *window = createWindowForScreen(screen);
    if (!setupWallpaperPlugin(window, entry)) {
        delete window;
        return;
    }

    m_windows.insert(screen, window);

    window->show();

    if (oldWindow) {
        // Close the old window once the new one has drawn its first frame
        connect(window, &QQuickWindow::frameSwapped, oldWindow, &QObject::deleteLater, Qt::SingleShotConnection);

        // Fallback in case the window never renders (for example when the output is turned off).
        auto *fallback = new QTimer(window);
        fallback->setSingleShot(true);
        fallback->setInterval(2000);
        connect(fallback, &QTimer::timeout, oldWindow, &QObject::deleteLater);
        fallback->start();
    }
}

void WallpaperApp::discardWindow(WallpaperWindow *window)
{
    if (!window) {
        return;
    }

    window->deleteLater();
}

#include "moc_wallpaperapp.cpp"
