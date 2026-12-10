/*
    SPDX-FileCopyrightText: 2010 Ivan Cukic <ivan.cukic(at)kde.org>
    SPDX-FileCopyrightText: 2013 Martin Klapetek <mklapetek(at)kde.org>
    SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com
    SPDX-FileCopyrightText: 2026 Kai Uwe Broulik <kde@broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QColor>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QSet>
#include <QUrl>

#include <KConfigGroup>
#include <KConfigLoader>
#include <KConfigPropertyMap>
#include <KCrash>
#include <KDirWatch>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <KPackage/PackageLoader>
#include <PlasmaActivities/Consumer>
#include <PlasmaQuick/PlasmaQuick>

#include <outputorderwatcher.h>

#include <config-workspace.h>

#include <algorithm>

#include "wallpaperapp.h"
#include "wallpaperappadaptor.h"
#include "wallpaperviewadaptor.h"

#include "debug.h"

#if HAVE_SYSTEMD
#include <systemd/sd-daemon.h>
#endif

#include <iostream>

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
{
    KCrash::initialize();

    m_outputOrderWatcher = std::make_unique<OutputOrderWatcher>(this);
    m_engine = PlasmaQuick::globalEngine();

    setQuitOnLastWindowClosed(false);

    KLocalization::setupLocalizedContext(m_engine.get());

    QCommandLineParser parser;
    QCommandLineOption outputOption({u"o"_s, u"output"_s}, i18n("Output name (e.g. eDP-1, if not specified all outputs are used)"), u"output"_s);
    QCommandLineOption configOption({u"c"_s, u"config"_s}, i18n("Config file(s)/dir(s) to read"), u"names"_s);
    QCommandLineOption noDBusOption(u"no-dbus"_s, i18n("Don't register the D-Bus service"));
    QCommandLineOption noRespawnOption({u"n"_s, u"no-respawn"_s}, i18n("Do not restart plasma-wallpaper automatically after a crash"));
    QCommandLineOption forceImageAnimationOption(u"force-image-animation"_s, i18n("Force animated wallpaper images to continue playing when covered"));
    QCommandLineOption layerOption({u"l"_s, u"layer"_s}, i18n("The layer to use for the wallpaper (wallpaper (default), background, bottom, top)"), u"layer"_s);

    parser.addOption(outputOption);
    parser.addOption(configOption);
    parser.addOption(noDBusOption);
    parser.addOption(noRespawnOption);
    parser.addOption(forceImageAnimationOption);
    parser.addOption(layerOption);

    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(*this);

    if (!parser.isSet(noRespawnOption)) {
        KCrash::setFlags(KCrash::AutoRestart);
    }

    if (const QString layerString = parser.value(layerOption); !layerString.isEmpty()) {
        if (layerString == "top"_L1) {
            m_defaultLayer = WallpaperWindow::Layer::Top;
        } else if (layerString == "bottom"_L1) {
            m_defaultLayer = WallpaperWindow::Layer::Bottom;
        } else if (layerString == "background"_L1) {
            m_defaultLayer = WallpaperWindow::Layer::Background;
        } else if (layerString == "wallpaper"_L1) {
            m_defaultLayer = WallpaperWindow::Layer::Wallpaper;
        } else {
            std::cerr << "Unknown wallpaper layer " << qPrintable(layerString) << std::endl;
            parser.showHelp(2);
        }
    }

    m_output = parser.value(outputOption);
    m_useDBus = !parser.isSet(noDBusOption);
    m_forceImageAnimation = parser.isSet(forceImageAnimationOption);

    if (m_useDBus) {
        QDBusConnection::sessionBus().interface()->registerService(QStringLiteral("org.kde.PlasmaLoading"),
                                                                   QDBusConnectionInterface::ServiceQueueOptions::ReplaceExistingService);
    }

    m_configReloadTimer.setSingleShot(true);
    m_configReloadTimer.setInterval(50);
    connect(&m_configReloadTimer, &QTimer::timeout, this, &WallpaperApp::reloadConfig);

    initConfig(parser.values(configOption));

    if (!m_usesCustomConfig) {
        const auto globalConfig = KSharedConfig::openConfig();
        m_globalConfigWatcher = KConfigWatcher::create(globalConfig);
        connect(m_globalConfigWatcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &, const QByteArrayList &names) {
            if (names.contains(QByteArrayLiteral("accentColorFromWallpaper"))) {
                updateAccentColorFromWallpaperEnabled();
            }
        });
        updateAccentColorFromWallpaperEnabled();

        m_activityConsumer = new KActivities::Consumer(this);
        connect(m_activityConsumer, &KActivities::Consumer::currentActivityChanged, this, &WallpaperApp::applyConfiguration);
        connect(m_activityConsumer, &KActivities::Consumer::serviceStatusChanged, this, &WallpaperApp::activitiesStatusChanged);
        connect(m_activityConsumer, &KActivities::Consumer::activityAdded, this, &WallpaperApp::updateScreens);
        connect(m_activityConsumer, &KActivities::Consumer::activityRemoved, this, &WallpaperApp::updateScreens);

        // PlasmaShell emits this when it changes wallpaper plugin/settings via DBus.
        // This is more robust than relying only on KConfigWatcher+Notify.
        QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.plasmashell"),
                                              QStringLiteral("/PlasmaShell"),
                                              QStringLiteral("org.kde.PlasmaShell"),
                                              QStringLiteral("wallpaperChanged"),
                                              this,
                                              SLOT(onWallpaperChanged(uint)));
    }

    connect(m_outputOrderWatcher.get(), &OutputOrderWatcher::outputOrderChanged, this, &WallpaperApp::updateScreens);
    connect(qApp, &QGuiApplication::screenAdded, this, &WallpaperApp::updateScreens);
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        delete m_adaptors.take(screen);
    });

    updateScreens();

    if (m_useDBus) {
        new WallpaperAppAdaptor(this);
        QDBusConnection::sessionBus().registerObject(u"/org/kde/plasma/wallpaper"_s, this);
        if (!QDBusConnection::sessionBus().registerService(u"org.kde.plasma.wallpaper"_s)) {
            qCCritical(WALLPAPER_APP) << "Failed to register wallpaper service on DBus";
        }
    }
}

WallpaperApp::~WallpaperApp() = default;

uint WallpaperApp::accentColor()
{
    Q_ASSERT(calledFromDBus());

    if (m_usesCustomConfig || !m_accentColorFromWallpaperEnabled) {
        return 0;
    }

    WallpaperWindow *primaryWindow = primaryScreenWindow();
    if (!primaryWindow) {
        return 0;
    }

    if (!primaryWindow->accentColorReady()) {
        setDelayedReply(true);
        m_accentColorRequests.append(message());
        return 0;
    }

    return primaryWindow->accentColor().rgba();
}

void WallpaperApp::updateAccentColorFromWallpaperEnabled()
{
    bool enabled = false;
    if (!m_usesCustomConfig && m_useDBus) {
        enabled = KConfigGroup(KSharedConfig::openConfig(), u"General"_s).readEntry("accentColorFromWallpaper", false);
    }

    if (m_accentColorFromWallpaperEnabled == enabled) {
        return;
    }
    m_accentColorFromWallpaperEnabled = enabled;

    for (auto *window : std::as_const(m_windows)) {
        window->setAccentColorFromWallpaperEnabled(enabled);
    }
}

void WallpaperApp::notifyAccentColorChanged()
{
    if (!m_useDBus) {
        return;
    }

    WallpaperWindow *window = primaryScreenWindow();
    if (!window) {
        return;
    }

    const bool ready = window->accentColorReady();
    const uint color = window->accentColor().rgba();
    const bool colorChanged = m_lastAccentColor != color;
    const bool readyChanged = m_lastAccentColorReady != ready;
    const bool windowChanged = m_lastAccentColorWindow != window;
    if (!colorChanged && !readyChanged && !windowChanged) {
        return;
    }

    m_lastAccentColor = color;
    m_lastAccentColorReady = ready;
    m_lastAccentColorWindow = window;
    Q_EMIT accentColorChanged();

    for (const auto &request : std::as_const(m_accentColorRequests)) {
        // We reply to a properties Get request, so signature must be 'v' and not 'u'!
        // QVariant also unwraps it, so we must put it in a QDBusVariant...
        QDBusConnection::sessionBus().send(request.createReply(QVariant::fromValue(QDBusVariant{color})));
    }
    m_accentColorRequests.clear();

    if (!colorChanged) {
        return;
    }

    QDBusMessage signal = QDBusMessage::createSignal(u"/org/kde/plasma/wallpaper"_s, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    signal.setArguments({
        u"org.kde.plasma.wallpaper"_s,
        QVariantMap{{u"AccentColor"_s, color}},
        // Don't send it out, only invalidate and calculate again when someone actually asks for it.
        QStringList{} // invalidarted
    });
    QDBusConnection::sessionBus().send(signal);
}

void WallpaperApp::ReloadConfiguration()
{
    reloadConfig();
}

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
    if (m_activityConsumer && m_activityConsumer->serviceStatus() == KActivities::Consumer::Unknown) {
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

    // Set this before applyConfiguration() so wallpaperLoadingChanged() actually updates.
    m_initialScreensCreated = true;
    applyConfiguration();
}

void WallpaperApp::initConfig(const QStringList &configNames)
{
    if (!configNames.isEmpty()) {
        m_usesCustomConfig = true;
        const QString configName = configNames.first();
        const bool absoluteConfigPath = QDir::isAbsolutePath(configName);
        qCDebug(WALLPAPER_APP) << "Reading custom config from" << configName;
        m_config = KSharedConfig::openConfig(configName, absoluteConfigPath ? KConfig::SimpleConfig : KConfig::FullConfig);

        QStringList additionalConfigSources;
        for (qsizetype i = 1; i < configNames.size(); ++i) {
            const QString &configName = configNames.at(i);
            if (configName.startsWith('/'_L1)) {
                if (QFileInfo fileInfo{configName}; fileInfo.isDir()) {
                    QDir dir{configName};
                    const auto entryInfoList = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::LocaleAware);
                    for (const QFileInfo &fi : entryInfoList) {
                        const QString dropInConfigPath = fi.absoluteFilePath();
                        qCDebug(WALLPAPER_APP) << "Adding additional config" << dropInConfigPath << "from dir" << configName;
                        additionalConfigSources << fi.absoluteFilePath();
                    }
                    continue;
                }
            }

            qCDebug(WALLPAPER_APP) << "Adding additional config" << configName;
            additionalConfigSources << configName;
        }
        m_config->addConfigSources(additionalConfigSources);
    } else {
        const QString configName = QStringLiteral("plasma-%1-appletsrc").arg(defaultShell());
        qCDebug(WALLPAPER_APP) << "Reading default plasma config from" << configName;
        m_config = KSharedConfig::openConfig(configName, KConfig::SimpleConfig);
    }

    const QString configName = m_config->name();
    // KConfigWatcher doesn't support watching absolute paths.
    if (QDir::isAbsolutePath(configName)) {
        m_configDirWatch = new KDirWatch(this);
        m_configDirWatch->addFile(configName);

        auto scheduleAbsoluteConfigReload = [this, configName](const QString &path) {
            qCritical() << "KDIRWATCH" << path;
            if (QDir::cleanPath(path) == QDir::cleanPath(configName)) {
                // KConfig may replace the file atomically, so reattach the file watch.
                m_configDirWatch->addFile(configName);
                scheduleConfigReload();
            }
        };
        connect(m_configDirWatch, &KDirWatch::dirty, this, scheduleAbsoluteConfigReload);
        connect(m_configDirWatch, &KDirWatch::created, this, scheduleAbsoluteConfigReload);
        connect(m_configDirWatch, &KDirWatch::deleted, this, scheduleAbsoluteConfigReload);
    } else {
        m_configWatcher = KConfigWatcher::create(m_config);
        connect(m_configWatcher.data(), &KConfigWatcher::configChanged, this, &WallpaperApp::onConfigChanged);
    }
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
            qCInfo(WALLPAPER_APP) << "No config for screen" << screenId << "on" << screen->name() << "(yet), using default";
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

        if (window) {
            if (m_useDBus) {
                auto *adaptor = m_adaptors.value(screen);
                if (!adaptor) {
                    QString objectPath = screen->name();
                    // TODO sanitize
                    objectPath.replace('-'_L1, '_'_L1);
                    objectPath.prepend(QStringLiteral("/org/kde/plasma/wallpaper/views/"));
                    adaptor = new WallpaperViewAdaptor(objectPath);
                    m_adaptors.insert(screen, adaptor);
                }

                adaptor->handleWallpaperItem(window->wallpaperItem());
            }

            const bool isPrimary = screen == m_screens.value(0) && !m_usesCustomConfig;
            window->setPrimaryScreen(isPrimary);
            window->setAccentColorFromWallpaperEnabled(m_accentColorFromWallpaperEnabled);
            if (isPrimary) {
                connect(window, &WallpaperWindow::accentColorChanged, this, &WallpaperApp::notifyAccentColorChanged, Qt::UniqueConnection);
            }
            connect(window, &WallpaperWindow::loadingChanged, this, &WallpaperApp::wallpaperLoadingChanged);

            window->show();
        } else {
            qCCritical(WALLPAPER_APP) << "Failed to create wallpaper window for screen" << screenId << "on" << screen->name();
        }

        if (window && !window->isVisible()) {
            window->show();
        }
    }

    notifyAccentColorChanged();
    wallpaperLoadingChanged();
}

void WallpaperApp::onConfigChanged(const KConfigGroup &group, const QByteArrayList &names)
{
    QStringList parts;
    for (KConfigGroup current = group; current.isValid() && current.name() != QLatin1String("<default>"); current = current.parent()) {
        parts.prepend(current.name());
    }

    const QString path = parts.join('/'_L1);

    bool relevant = false;

    if (m_usesCustomConfig) {
        const KConfigGroup greeterGroup(m_config, QStringLiteral("Greeter"));
        const QString containmentId = greeterGroup.readEntry(QStringLiteral("ContainmentId"));
        const QString containmentWallpaperPath = QStringLiteral("Containments/%1/Wallpaper").arg(containmentId);
        relevant =
            (path == "Greeter"_L1 && (names.contains("WallpaperPlugin"_ba) || names.contains("WallpaperPluginId"_ba) || names.contains("ContainmentId"_ba))) //
            || path.startsWith("Greeter/Wallpaper/"_L1) //
            || (!containmentId.isEmpty() && (path == containmentWallpaperPath || path.startsWith(containmentWallpaperPath + '/'_L1)));
    } else {
        if (path.startsWith("Containments/"_L1)) {
            // ewww......
            relevant = path.contains("/Wallpaper"_L1) //
                || names.contains("wallpaperplugin"_ba) //
                || names.contains("activityId"_ba) //
                || names.contains("lastScreen"_ba);
        }
    }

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
    const auto makeEntry = [](const KConfigGroup &group, const QString &containmentId) {
        QString plugin = group.readEntry(QStringLiteral("WallpaperPlugin")); // kscreenlocker.
        if (plugin.isEmpty()) {
            plugin = group.readEntry(QStringLiteral("WallpaperPluginId")); // plasma-login-manager.
        }
        if (plugin.isEmpty()) {
            plugin = group.readEntry(QStringLiteral("wallpaperplugin")); // plasma.
        }
        if (plugin.isEmpty()) {
            plugin = defaultWallpaperPlugIn();
        }

        WallpaperEntry entry;
        entry.containmentId = containmentId;
        entry.plugin = plugin;
        return entry;
    };

    if (m_usesCustomConfig) {
        KConfigGroup group(m_config, QStringLiteral("Greeter"));
        // The wallpaper KCM preview points at the selected screen/activity's containment
        // so it can reuse the KConfigLoader it already has.
        return makeEntry(group, group.readEntry(QStringLiteral("ContainmentId")));
    } else {
        Q_ASSERT(m_activityConsumer);
        KConfigGroup containments(m_config, QStringLiteral("Containments"));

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
    }
    return std::nullopt;
}

WallpaperWindow *WallpaperApp::createWindowForScreen(QScreen *screen)
{
    auto *window = new WallpaperWindow(m_defaultLayer, screen, m_engine.get());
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

WallpaperWindow *WallpaperApp::primaryScreenWindow() const
{
    return m_windows.value(m_screens.value(0));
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

    KConfigGroup cfg;
    if (m_usesCustomConfig && entry.containmentId.isEmpty()) {
        // TODO configurable group?
        cfg = KConfigGroup(m_config, QStringLiteral("Greeter"));
    } else {
        KConfigGroup containments(m_config, QStringLiteral("Containments"));
        cfg = containments.group(entry.containmentId);
    }

    cfg = cfg.group(QStringLiteral("Wallpaper")).group(entry.plugin);

    KConfigLoader *configLoader;
    if (xmlPath.isEmpty()) {
        configLoader = new KConfigLoader(cfg, nullptr, window);
    } else {
        QFile file(xmlPath);
        configLoader = new KConfigLoader(cfg, &file, window);
    }

    const bool forceImageAnimation = m_forceImageAnimation && entry.plugin == QStringLiteral("org.kde.image") && !cfg.hasKey("ForceImageAnimation");
    if (forceImageAnimation) {
        configLoader->removeItem(QStringLiteral("ForceImageAnimation"));
    }

    auto *wallpaperConfig = new KConfigPropertyMap(configLoader, window);
    wallpaperConfig->setNotify(true);
    if (forceImageAnimation) {
        wallpaperConfig->insert(QStringLiteral("ForceImageAnimation"), true);
    }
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

    auto *component = new QQmlComponent(window->engine(), wallpaperPackage.fileUrl("mainscript"), window);
    if (component->isError()) {
        qWarning() << "Failed to load wallpaper component:" << component->errors();
        return false;
    }

    auto *wallpaperContext = new QQmlContext(window->rootContext(), window);
    auto *localizedContext = new KLocalizedQmlContext(wallpaperContext);
    wallpaperContext->setContextObject(localizedContext);
    QQmlEngine::setContextForObject(localizedContext, wallpaperContext);

    const QString rootPath = wallpaperPackage.metadata().value(QStringLiteral("X-Plasma-RootPath"));
    const QString translationDomain = QStringLiteral("plasma_wallpaper_") + (rootPath.isEmpty() ? wallpaperPackage.metadata().pluginId() : rootPath);
    localizedContext->setTranslationDomain(translationDomain);

    const QString translationsPath = wallpaperPackage.filePath("translations");
    if (!translationsPath.isEmpty()) {
        KLocalizedString::addDomainLocaleDir(translationDomain.toLatin1(), translationsPath);
    }

    auto wallpaperContainer = window->contentItem();
    QObject *wallpaperObject = component->beginCreate(wallpaperContext);
    auto wallpaperItem = qobject_cast<QQuickItem *>(wallpaperObject);
    if (!wallpaperItem) {
        qWarning() << "Failed to create wallpaper root object:" << component->errors();
        if (wallpaperObject) {
            component->completeCreate();
            delete wallpaperObject;
        }
        return false;
    }

    // Keep the established wallpaper plugin context property available to
    // existing packages. Some packages use it in child components and config
    // pages even when the root item's properties are also exposed directly.
    if (!qEnvironmentVariableIntValue("PLASMA_NO_CONTEXTPROPERTIES")) {
        wallpaperContext->setContextProperty(QStringLiteral("wallpaper"), wallpaperItem);
    }

    const QVariantMap properties = {{QStringLiteral("parent"), QVariant::fromValue(wallpaperContainer)},
                                    {QStringLiteral("configuration"), QVariant::fromValue(wallpaperConfig)},
                                    {QStringLiteral("pluginName"), entry.plugin},
                                    {QStringLiteral("width"), wallpaperContainer->width()},
                                    {QStringLiteral("height"), wallpaperContainer->height()}};
    component->setInitialProperties(wallpaperObject, properties);
    component->completeCreate();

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

void WallpaperApp::wallpaperLoadingChanged()
{
    if (!m_initialScreensCreated) {
        return;
    }

    bool ready = true;
    for (auto *window : std::as_const(m_windows)) {
        ready = ready && !window->loading();
    }

    if (ready) {
        for (auto *window : std::as_const(m_windows)) {
            window->setExposeEnabled(true);
        }

        if (m_initialScreensCreated && !m_ready) {
#if HAVE_SYSTEMD
            if (m_useDBus) {
                sd_notify(0, "READY=1");
                QDBusConnection::sessionBus().unregisterService(QStringLiteral("org.kde.PlasmaLoading"));
            }
#endif
            m_ready = true;
        }
    }
}

#include "moc_wallpaperapp.cpp"
