/*
    SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2021 Benjamin Port <benjamin.port@enioka.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "klookandfeelmanager.h"
#include "klookandfeelmanifest.h"
// Qt
#include <KJob>
#include <KPackage/Package>
#include <KPackage/PackageJob>
#include <KPackage/PackageLoader>
#include <KSycoca>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class LookAndFeelManagerTest : public QObject
{
    /**
     *  Following tests ensure lookandfeel configuration are saved to kdedefaults,
     *  and configuration (kdeglobals, kwinrc...) from XDG_CONFIG_HOME return default value.
     *
     *  Because test don't have a modified XDG_CONFIG_DIRS with kdedefault dir added,
     *  we can easily check XDG_CONFIG_HOME values have default value and still using cascade/global behavior
     */
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void testWidgetStyle();
    void testColors();
    void testIcons();
    void testPlasmaTheme();
    void testCursorTheme();
    void testSplashScreen();
    void testWindowSwitcher();
    void testSave();
    void testPackageContents();
    void testRemoveWithoutColorSchemeName();
    void testRemoveSavedTheme();
    void testNoSplashScreen();
    void testSnapshotSplashScreen_data();
    void testSnapshotSplashScreen();
    void testRemoveStaysInsideFolders();

private:
    QDir m_configDir;
    QDir m_dataDir;
    KLookAndFeelManager *m_lookAndFeel;
};

void LookAndFeelManagerTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qunsetenv("XDG_CONFIG_DIRS");

    m_configDir = QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation));
    m_configDir.removeRecursively();

    m_dataDir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    m_dataDir.removeRecursively();

    QVERIFY(m_configDir.mkpath(u"."_s));

    // we need an existing colorscheme file, even if empty
    QVERIFY(m_dataDir.mkpath(QStringLiteral("color-schemes")));
    QFile f(m_dataDir.path() + QStringLiteral("/color-schemes/TestValue.colors"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();

    const QString packagePath = QFINDTESTDATA("lookandfeel");
    const QString packageRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/plasma/look-and-feel/";
    auto installJob = KPackage::PackageJob::install(QStringLiteral("Plasma/LookAndFeel"), packagePath, packageRoot);
    connect(installJob, &KJob::result, this, [installJob]() {
        QCOMPARE(installJob->errorText(), QString());
        QCOMPARE(installJob->error(), KJob::NoError);
        QVERIFY(installJob->package().isValid());
    });
    QSignalSpy spy(installJob, &KPackage::PackageJob::finished);
    spy.wait();

    KConfig config(u"kdeglobals"_s);
    KConfigGroup cg(&config, u"KDE"_s);
    cg.writeEntry("LookAndFeelPackage", "org.kde.test");
    cg.sync();
    m_lookAndFeel = new KLookAndFeelManager(this);
}

void LookAndFeelManagerTest::cleanupTestCase()
{
    m_configDir.removeRecursively();
    m_dataDir.removeRecursively();
}

void LookAndFeelManagerTest::testWidgetStyle()
{
    // We have to use an actual theme name here because setWidgetStyle checks
    // if the theme can actually be used before it changes the config
    m_lookAndFeel->setWidgetStyle(QStringLiteral("Fusion"));

    KConfig config(QStringLiteral("kdeglobals"));
    KConfigGroup cg(&config, u"KDE"_s);
    QCOMPARE(cg.readEntry("widgetStyle", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kdeglobals", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"KDE"_s);
    QCOMPARE(cgd.readEntry("widgetStyle", QString()), QStringLiteral("Fusion"));

    // Test that a fake style is not actually written to config
    m_lookAndFeel->setWidgetStyle(QStringLiteral("customStyle"));
    QCOMPARE(cgd.readEntry("widgetStyle", QString()), QStringLiteral("Fusion"));
}

void LookAndFeelManagerTest::testColors()
{
    // TODO: test colorFile as well
    m_lookAndFeel->setColors(QStringLiteral("customTestValue"), QString());

    KConfig config(QStringLiteral("kdeglobals"));
    KConfigGroup cg(&config, u"General"_s);
    QCOMPARE(cg.readEntry("ColorScheme", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kdeglobals", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"General"_s);
    QCOMPARE(cgd.readEntry("ColorScheme", QString()), QStringLiteral("customTestValue"));
}

void LookAndFeelManagerTest::testIcons()
{
    m_lookAndFeel->setIcons(QStringLiteral("customTestValue"));

    KConfig config(QStringLiteral("kdeglobals"));
    KConfigGroup cg(&config, u"Icons"_s);
    QCOMPARE(cg.readEntry("Theme", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kdeglobals", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"Icons"_s);
    QCOMPARE(cgd.readEntry("Theme", QString()), QStringLiteral("customTestValue"));
}

void LookAndFeelManagerTest::testPlasmaTheme()
{
    m_lookAndFeel->setPlasmaTheme(QStringLiteral("customTestValue"));

    KConfig config(QStringLiteral("plasmarc"));
    KConfigGroup cg(&config, u"Theme"_s);
    QCOMPARE(cg.readEntry("name", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/plasmarc", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"Theme"_s);
    QCOMPARE(cgd.readEntry("name", QString()), QStringLiteral("customTestValue"));
}

void LookAndFeelManagerTest::testCursorTheme()
{
    m_lookAndFeel->setCursorTheme(QStringLiteral("customTestValue"));

    KConfig config(QStringLiteral("kcminputrc"));
    KConfigGroup cg(&config, u"Mouse"_s);
    QCOMPARE(cg.readEntry("cursorTheme", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kcminputrc", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"Mouse"_s);
    QCOMPARE(cgd.readEntry("cursorTheme", QString()), QStringLiteral("customTestValue"));
}

void LookAndFeelManagerTest::testSplashScreen()
{
    m_lookAndFeel->setSplashScreen(QStringLiteral("customTestValue"));

    KConfig config(QStringLiteral("ksplashrc"));
    KConfigGroup cg(&config, u"KSplash"_s);
    QCOMPARE(cg.readEntry("Theme", QString()), QString());
    QCOMPARE(cg.readEntry("Engine", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/ksplashrc", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"KSplash"_s);
    QCOMPARE(cgd.readEntry("Theme", QString()), QStringLiteral("customTestValue"));
    QCOMPARE(cgd.readEntry("Engine", QString()), QStringLiteral("KSplashQML"));
}

void LookAndFeelManagerTest::testWindowSwitcher()
{
    m_lookAndFeel->setWindowSwitcher(QStringLiteral("customTestValue"));

    KConfig config(QStringLiteral("kwinrc"));
    KConfigGroup cg(&config, u"TabBox"_s);
    QCOMPARE(cg.readEntry("LayoutName", QString()), QString());

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kwinrc", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"TabBox"_s);
    QCOMPARE(cgd.readEntry("LayoutName", QString()), QStringLiteral("customTestValue"));
}

void LookAndFeelManagerTest::testSave()
{
    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/LookAndFeel"), QStringLiteral("org.kde.test"));
    m_lookAndFeel->save(package, KLookAndFeelManager::Empty);

    // On real setup we read entries from kdedefaults directory (XDG_CONFIG_DIRS is modified but not in test scenario)

    KConfig config(QStringLiteral("kdeglobals"));
    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kdeglobals", KConfig::SimpleConfig);
    KConfigGroup cg(&config, u"KDE"_s);
    KConfigGroup cgd(&configDefault, u"KDE"_s);
    // See comment in testWidgetStyle
    QCOMPARE(cg.readEntry("widgetStyle", QString()), QString());
    QCOMPARE(cgd.readEntry("widgetStyle", QString()), QStringLiteral("Fusion"));

    cg = KConfigGroup(&config, u"General"_s);
    cgd = KConfigGroup(&configDefault, u"General"_s);
    // save() capitalizes the ColorScheme
    QCOMPARE(cg.readEntry("ColorScheme", QString()), QString());
    QCOMPARE(cgd.readEntry("ColorScheme", QString()), QStringLiteral("customTestValue"));

    cg = KConfigGroup(&config, u"Icons"_s);
    cgd = KConfigGroup(&configDefault, u"Icons"_s);
    QCOMPARE(cg.readEntry("Theme", QString()), QString());
    QCOMPARE(cgd.readEntry("Theme", QString()), QStringLiteral("customTestValue"));

    KConfig plasmaConfig(QStringLiteral("plasmarc"));
    KConfig plasmaConfigDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/plasmarc", KConfig::SimpleConfig);
    cg = KConfigGroup(&plasmaConfig, u"Theme"_s);
    cgd = KConfigGroup(&plasmaConfigDefault, u"Theme"_s);
    QCOMPARE(cg.readEntry("name", QString()), QString());
    QCOMPARE(cgd.readEntry("name", QString()), QStringLiteral("customTestValue"));

    KConfig inputConfig(QStringLiteral("kcminputrc"));
    KConfig inputConfigDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kcminputrc", KConfig::SimpleConfig);
    cg = KConfigGroup(&inputConfig, u"Mouse"_s);
    cgd = KConfigGroup(&inputConfigDefault, u"Mouse"_s);
    QCOMPARE(cg.readEntry("cursorTheme", QString()), QString());
    QCOMPARE(cgd.readEntry("cursorTheme", QString()), QStringLiteral("customTestValue"));

    KConfig splashConfig(QStringLiteral("ksplashrc"));
    KConfig splashConfigDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/ksplashrc", KConfig::SimpleConfig);
    cg = KConfigGroup(&splashConfig, u"KSplash"_s);
    cgd = KConfigGroup(&splashConfigDefault, u"KSplash"_s);
    QCOMPARE(cg.readEntry("Theme", QString()), QString());
    QCOMPARE(cg.readEntry("Engine", QString()), QString());
    QCOMPARE(cgd.readEntry("Theme", QString()), QStringLiteral("customTestValue"));
    QCOMPARE(cgd.readEntry("Engine", QString()), QStringLiteral("KSplashQML"));

    KConfig kwinConfig(QStringLiteral("kwinrc"));
    KConfig kwinConfigDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/kwinrc", KConfig::SimpleConfig);
    cg = KConfigGroup(&kwinConfig, u"TabBox"_s);
    cgd = KConfigGroup(&kwinConfigDefault, u"TabBox"_s);
    QCOMPARE(cg.readEntry("LayoutName", QString()), QString());
    QCOMPARE(cgd.readEntry("LayoutName", QString()), QStringLiteral("customTestValue"));
}

void LookAndFeelManagerTest::testPackageContents()
{
    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/LookAndFeel"));
    package.setPath(QFINDTESTDATA("lookandfeel"));
    QVERIFY(package.isValid());

    const KLookAndFeelManager::Contents contents = m_lookAndFeel->packageContents(package);
    QVERIFY(contents.testFlag(KLookAndFeelManager::Colors));
    QVERIFY(contents.testFlag(KLookAndFeelManager::Icons));
    // Fonts are read from [kdeglobals][General]
    QVERIFY(contents.testFlag(KLookAndFeelManager::Fonts));
}

void LookAndFeelManagerTest::testRemoveWithoutColorSchemeName()
{
    // A global theme can come with its own colors file, without naming a color scheme.
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir packageDir(tempDir.filePath(u"package"_s));
    QVERIFY(packageDir.mkpath(u"contents"_s));
    QFile metaData(packageDir.filePath(u"metadata.json"_s));
    QVERIFY(metaData.open(QIODevice::WriteOnly));
    metaData.write(R"({ "KPackageStructure": "Plasma/LookAndFeel", "X-KPackage-Dependencies": ["kns://colorschemes.knsrc/api.kde-look.org/1"] })");
    metaData.close();
    QVERIFY(QFile(packageDir.filePath(u"contents/colors"_s)).open(QIODevice::WriteOnly));
    QVERIFY(QFile(packageDir.filePath(u"contents/defaults"_s)).open(QIODevice::WriteOnly));

    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(u"Plasma/LookAndFeel"_s);
    package.setPath(packageDir.path());
    QVERIFY(package.isValid());
    QVERIFY(m_lookAndFeel->packageContents(package).testFlag(KLookAndFeelManager::Colors));

    QVERIFY(m_lookAndFeel->remove(package, KLookAndFeelManager::Colors));
    QVERIFY(!packageDir.exists());

    // Color schemes that don't belong to the theme are kept.
    QVERIFY(QFile::exists(m_dataDir.filePath(u"color-schemes/TestValue.colors"_s)));
}

void LookAndFeelManagerTest::testRemoveSavedTheme()
{
    // A theme saved by the user only refers to its color scheme, which must survive.
    const QString colorSchemePath = m_dataDir.filePath(u"color-schemes/Saved.colors"_s);
    QVERIFY(QFile(colorSchemePath).open(QIODevice::WriteOnly));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir packageDir(tempDir.filePath(u"package"_s));

    KLookAndFeelManifest manifest;
    manifest.setId(u"org.kde.test.saved"_s);
    manifest.setName(u"Saved"_s);
    manifest.setColorScheme(u"Saved"_s);
    manifest.write(packageDir.path());

    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(u"Plasma/LookAndFeel"_s);
    package.setPath(packageDir.path());
    QVERIFY(package.isValid());

    QVERIFY(m_lookAndFeel->remove(package, KLookAndFeelManager::AllSettings));
    QVERIFY(!packageDir.exists());
    QVERIFY(QFile::exists(colorSchemePath));
}

void LookAndFeelManagerTest::testNoSplashScreen()
{
    m_lookAndFeel->setSplashScreen(QStringLiteral("None"));

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/ksplashrc", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"KSplash"_s);
    QCOMPARE(cgd.readEntry("Theme", QString()), QStringLiteral("None"));
    QCOMPARE(cgd.readEntry("Engine", QString()), QStringLiteral("none"));
}

void LookAndFeelManagerTest::testSnapshotSplashScreen_data()
{
    QTest::addColumn<QString>("theme");
    QTest::addColumn<QString>("engine");

    QTest::addRow("custom") << QStringLiteral("customSplash") << QStringLiteral("KSplashQML");
    QTest::addRow("none") << QStringLiteral("None") << QStringLiteral("none");
}

void LookAndFeelManagerTest::testSnapshotSplashScreen()
{
    QFETCH(QString, theme);
    QFETCH(QString, engine);

    {
        KConfig config(QStringLiteral("ksplashrc"));
        KConfigGroup cg(&config, u"KSplash"_s);
        cg.writeEntry("Theme", theme);
        cg.writeEntry("Engine", engine);
    }

    QTemporaryDir packageDir;
    QVERIFY(packageDir.isValid());

    KLookAndFeelManifest manifest = KLookAndFeelManifest::snapshot();
    manifest.setId(QStringLiteral("org.kde.test.snapshot"));
    manifest.setName(QStringLiteral("Snapshot"));
    manifest.write(packageDir.path());

    // Switch to another splash screen in the meantime.
    m_lookAndFeel->setSplashScreen(QStringLiteral("otherSplash"));

    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/LookAndFeel"));
    package.setPath(packageDir.path());
    QVERIFY(package.isValid());
    m_lookAndFeel->save(package, KLookAndFeelManager::SplashScreen);

    KConfig configDefault(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdedefaults/ksplashrc", KConfig::SimpleConfig);
    KConfigGroup cgd(&configDefault, u"KSplash"_s);
    QCOMPARE(cgd.readEntry("Theme", QString()), theme);
    QCOMPARE(cgd.readEntry("Engine", QString()), engine);
}

void LookAndFeelManagerTest::testRemoveStaysInsideFolders()
{
    // A wallpaper named ".." must not take everything else in the data folder with it.
    QVERIFY(m_dataDir.mkpath(u"wallpapers"_s));
    QVERIFY(m_dataDir.mkpath(u"LnfTestOther"_s));
    const QString otherFile = m_dataDir.filePath(u"LnfTestOther/file"_s);
    QVERIFY(QFile(otherFile).open(QIODevice::WriteOnly));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir packageDir(tempDir.filePath(u"package"_s));
    QVERIFY(packageDir.mkpath(u"contents"_s));
    QFile metaData(packageDir.filePath(u"metadata.json"_s));
    QVERIFY(metaData.open(QIODevice::WriteOnly));
    metaData.write(R"({ "KPackageStructure": "Plasma/LookAndFeel", "X-KPackage-Dependencies": ["kns://wallpaper.knsrc/api.kde-look.org/1"] })");
    metaData.close();
    {
        KConfig defaults(packageDir.filePath(u"contents/defaults"_s), KConfig::SimpleConfig);
        defaults.group(u"Wallpaper"_s).writeEntry("Image", "..");
    }

    KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(u"Plasma/LookAndFeel"_s);
    package.setPath(packageDir.path());
    QVERIFY(package.isValid());

    QVERIFY(m_lookAndFeel->remove(package, KLookAndFeelManager::AllSettings));
    QVERIFY(!packageDir.exists());
    QVERIFY(QFile::exists(otherFile));
}

QTEST_MAIN(LookAndFeelManagerTest)
#include "lookandfeelmanagertest.moc"
