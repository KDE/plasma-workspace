/*
    SPDX-FileCopyrightText: 2016 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QObject>

#include <QDBusConnection>
#include <QDir>
#include <QScopeGuard>
#include <QScreen>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <plasmaactivities/controller.h>
#include <qtestcase.h>

#include "../desktopview.h"
#include "../panelview.h"
#include "../screenpool.h"
#include "../shellcorona.h"
#include "config-plasma.h"
#include "mockcompositor.h"
#include "xdgoutputv1.h"

using namespace MockCompositor;

void copyDirectory(const QString &srcDir, const QString &dstDir)
{
    QDir targetDir(dstDir);
    QVERIFY(targetDir.mkpath(dstDir));
    QDirIterator it(srcDir, QDir::Filters(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Name), QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        QString path = it.filePath();
        QString relDestPath = path.last(it.filePath().length() - srcDir.length() - 1);
        if (it.fileInfo().isDir()) {
            QVERIFY(targetDir.mkpath(relDestPath));
        } else {
            QVERIFY(QFile::copy(path, dstDir + u'/' + relDestPath));
        }
    }
}

class ShellTest : public QObject, DefaultCompositor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")

    QScreen *insertScreen(const QRect &geometry, const QString &name);
    void setScreenOrder(const QStringList &order, bool expectOrderChanged);
    void resetScreen();
    Plasma::Containment *addTestPanel(const QString &plugin);

public Q_SLOTS:
    QString activeOutputName();

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void cleanup();

    void testScreenInsertion();
    void testPanelInsertion();
    void testSecondScreenInsertion();
    void testScreenRemovalBeforeAfterScreenOrderChanged();
    void testScreenRemovalRecyclingViews();
    void testScreenRemoval();
    void testReorderScreens_data();
    void testReorderScreens();
    void testReorderContainments();
    void testPanelSizeModes();
    void testOutputOrderChanged();
    void testPanelOnAllScreens();
    void testActivateLauncherMenu();
#if USE_SCRIPTING
    void testScriptPanelKeepsItsScreen();
#endif

private:
    ShellCorona *m_corona;
    QDir m_plasmaDir;
    // The output that activeOutputName() answers, the first one of the output order when empty
    QString m_activeOutputName;
};

QString ShellTest::activeOutputName()
{
    if (!m_activeOutputName.isEmpty()) {
        return m_activeOutputName;
    }
    if (outputOrder()->list().isEmpty()) {
        return {};
    }

    return outputOrder()->list().first();
}

QScreen *ShellTest::insertScreen(const QRect &geometry, const QString &name)
{
    QScreen *result = nullptr;

    auto doTest = [=, this](QScreen *&res) {
        int oldAppNumScreens = qApp->screens().size();
        int oldCoronaNumScreens = m_corona->numScreens();

        // Fake screen?
        if (qApp->screens().size() == 1 && qApp->screens()[0]->name().isEmpty()) {
            QCOMPARE(m_corona->numScreens(), 0);
            oldAppNumScreens = 0;
        }

        // QSignalSpy coronaAddedSpy(m_corona, SIGNAL(screenAdded(int)));
        QSignalSpy appAddedSpy(qGuiApp, SIGNAL(screenAdded(QScreen *)));
        //  QSignalSpy orderChangeSpy(m_corona->m_screenPool, &ScreenPool::screenOrderChanged);

        // Add a new output
        exec([=, this] {
            OutputData data;
            data.mode.resolution = {geometry.width(), geometry.height()};
            data.position = {geometry.x(), geometry.y()};
            data.physicalSize = data.mode.physicalSizeForDpi(96);
            data.connector = name;
            // NOTE: assumes that when a screen is added it will already have the final geometry
            add<Output>(data);
        });

        //  coronaAddedSpy.wait();
        QTRY_COMPARE(appAddedSpy.size(), 1);
        //   QTRY_COMPARE(orderChangeSpy.size(), 1);
        QCOMPARE(m_corona->numScreens(), oldCoronaNumScreens); // Corona has *not* been notified yer as setScreenOrder has not been called
        QCOMPARE(m_corona->m_desktopViewForScreen.count(), oldCoronaNumScreens);
        QCOMPARE(qApp->screens().size(), oldAppNumScreens + 1);
        //     QCOMPARE(coronaAddedSpy.size(), 1);
        //     result.first = coronaAddedSpy.takeFirst().at(0).value<int>();
        res = appAddedSpy.takeFirst().at(0).value<QScreen *>();
        QCOMPARE(res->name(), name);
        QCOMPARE(res->geometry(), geometry);
        /*    auto *cont = m_corona->m_desktopViewForScreen[result.first]->containment();
            QCOMPARE(cont->screen(), result.first);
            QCOMPARE(m_corona->containmentForScreen(result.first, m_corona->m_activityController->currentActivity(), QString()), cont);*/
    };
    doTest(result);
    return result;
}

void ShellTest::setScreenOrder(const QStringList &order, bool expectOrderChanged)
{
    QSignalSpy coronaScreenOrderSpy(m_corona, &ShellCorona::screenOrderChanged);

    exec([=, this] {
        outputOrder()->setList(order);
    });

    if (expectOrderChanged) {
        coronaScreenOrderSpy.wait();
        Q_ASSERT(coronaScreenOrderSpy.count() == 1);
        QCOMPARE(coronaScreenOrderSpy.count(), 1);
        auto newOrder = coronaScreenOrderSpy.takeFirst().at(0).value<QList<QScreen *>>();
        QCOMPARE(m_corona->m_desktopViewForScreen.size(), newOrder.size());
    } else {
        coronaScreenOrderSpy.wait(250);
        Q_ASSERT(coronaScreenOrderSpy.count() == 0);
        QCOMPARE(coronaScreenOrderSpy.count(), 0);
    }

    QCOMPARE(m_corona->m_desktopViewForScreen.size(), m_corona->m_screenPool->screenOrder().size());

    for (int i = 0; i < m_corona->m_screenPool->screenOrder().size(); ++i) {
        QVERIFY(m_corona->m_desktopViewForScreen.contains(i));
        QCOMPARE(m_corona->m_desktopViewForScreen[i]->containment()->screen(), i);
        QCOMPARE(m_corona->m_desktopViewForScreen[i]->screenToFollow(), m_corona->m_screenPool->screenOrder()[i]);
        QCOMPARE(m_corona->m_screenPool->screenOrder()[i]->name(), order[i]);
    }
}

// Resets the screen order and waits for the ui to be ready
void ShellTest::resetScreen()
{
    QSignalSpy screenOrderChangedSpy(m_corona, &ShellCorona::screenOrderChanged);
    setScreenOrder({u"WL-1"_s}, false);
    screenOrderChangedSpy.wait();
}

// Adds a panel and waits for the waitingPanels to be empty
Plasma::Containment *ShellTest::addTestPanel(const QString &plugin)
{
    QSignalSpy uiReadySpy(m_corona, &ShellCorona::screenUiReadyChanged);

    auto panelCont = m_corona->addPanel(plugin);

    // Wait and make sure the desktop and the new panel are loaded
    QTRY_VERIFY(m_corona->isScreenUiReady(panelCont->screen()));

    return panelCont;
}

void ShellTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qRegisterMetaType<QScreen *>();
    QVERIFY(QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.KWin")));
    QVERIFY(QDBusConnection::sessionBus().registerObject(QStringLiteral("/KWin"), this, QDBusConnection::ExportAllSlots));
    // Register KSplash so we dont start it accidentally which prevents ctest from exiting
    QVERIFY(QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.KSplash")));

    m_plasmaDir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u'/' + u"plasma");
    m_plasmaDir.removeRecursively();

    copyDirectory(QFINDTESTDATA("data/testpanel"), m_plasmaDir.absolutePath() + u"/plasmoids/org.kde.plasma.testpanel");
    copyDirectory(QFINDTESTDATA("data/testlauncher"), m_plasmaDir.absolutePath() + u"/plasmoids/org.kde.plasma.testlauncher");

    KConfigGroup cg(KSharedConfig::openConfig(), QStringLiteral("ScreenConnectors"));
    cg.deleteGroup();
    cg.sync();

    qApp->setProperty("org.kde.KActivities.core.disableAutostart", true);
    m_corona = new ShellCorona();
    m_corona->setShell(u"org.kde.plasma.nano"_s);
    m_corona->init();

    QTRY_COMPARE(QGuiApplication::screens().size(), 1);
    QCOMPARE(m_corona->screenPool()->screenOrder().size(), 1);
    QCOMPARE(QGuiApplication::screens().first()->name(), QStringLiteral("WL-1"));
    QCOMPARE(QGuiApplication::primaryScreen(), QGuiApplication::screens().first());
    QCOMPARE(QGuiApplication::primaryScreen(), m_corona->screenPool()->primaryScreen());
    QCOMPARE(m_corona->screenPool()->idForScreen(m_corona->screenPool()->primaryScreen()), 0);
    QCOMPARE(m_corona->screenPool()->screenForId(0)->name(), QStringLiteral("WL-1"));
}

void ShellTest::cleanupTestCase()
{
    exec([this] {
        outputOrder()->setList({u"WL-1"_s});
    });
    QCOMPOSITOR_COMPARE(getAll<Output>().size(), 1); // Only the default output should be left
    QTRY_COMPARE(QGuiApplication::screens().size(), 1);
    QTRY_VERIFY(m_corona->m_desktopViewForScreen[0]->containment()->isUiReady());

    insertScreen(QRect(1920, 0, 1920, 1080), QStringLiteral("DP-1"));
    setScreenOrder({u"WL-1"_s, u"DP-1"_s}, true);

    auto *panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    Q_ASSERT(m_corona->m_panelViews[panelCont]);
    m_corona->m_panelViews[panelCont]->moveToScreen(m_corona->m_screenPool->screenOrder()[1]);
    delete m_corona; // Implicitly tests 515234; if we regress, the test crashes!

    QTRY_VERIFY2(isClean(), qPrintable(dirtyMessage()));

    KConfigGroup cg(KSharedConfig::openConfig(), QStringLiteral("ScreenConnectors"));
    cg.deleteGroup();
    cg.sync();

    // m_plasmaDir.removeRecursively();
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/KWin"));
    QDBusConnection::sessionBus().unregisterService(QStringLiteral("org.kde.KWin"));
}

void ShellTest::cleanup()
{
    const int oldNumScreens = qApp->screens().size();
    const int oldCoronaNumScreens = m_corona->numScreens();
    QVERIFY(oldCoronaNumScreens <= oldNumScreens);
    QSignalSpy coronaRemovedSpy(m_corona, &ShellCorona::screenRemoved);

    QSignalSpy coronaScreenOrderSpy(m_corona, &ShellCorona::screenOrderChanged);
    exec([=, this] {
        for (int i = oldNumScreens - 1; i >= 0; --i) {
            remove(output(i));
        }
    });
    coronaScreenOrderSpy.wait();
    setScreenOrder({}, false);

    QTRY_COMPARE(coronaRemovedSpy.size(), oldCoronaNumScreens);

    // Cleanup all the containments that were created
    for (auto *c : m_corona->containments()) {
        if (c->containmentType() == Plasma::Containment::Panel || c->screen() != 0) {
            c->destroy();
        }
    }
    m_corona->m_waitingPanels.clear();

    QCOMPARE(m_corona->m_panelViews.size(), 0);
    QCOMPARE(m_corona->numScreens(), 0);
    QCOMPARE(qApp->screens().size(), 1);
    QCOMPARE(qApp->screens()[0]->name(), QString());
    insertScreen(QRect(0, 0, 1920, 1080), QStringLiteral("WL-1"));
    QCOMPARE(qApp->screens().size(), 1);
    setScreenOrder({u"WL-1"_s}, true);
}

void ShellTest::testScreenInsertion()
{
    const auto geom = QRect(1920, 0, 1920, 1080);
    const auto name = QStringLiteral("DP-1");
    auto result = insertScreen(geom, name);
    setScreenOrder({u"WL-1"_s, u"DP-1"_s}, true);
    QCOMPARE(result->geometry(), geom);
    QCOMPARE(qApp->screens().size(), 2);
    QCOMPARE(qApp->screens()[0]->geometry(), m_corona->m_desktopViewForScreen[0]->geometry());
    QCOMPARE(qApp->screens()[1]->geometry(), m_corona->m_desktopViewForScreen[1]->geometry());
    QCOMPARE(qApp->screens()[1]->name(), name);
}

void ShellTest::testPanelInsertion()
{
    resetScreen();
    QCOMPARE(m_corona->m_panelViews.size(), 0);
    auto panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    QCOMPARE(panelCont->pluginMetaData().pluginId(), QStringLiteral("org.kde.plasma.testpanel"));
    // If the panel fails to load (on ci plasma-desktop isn't here) we want the "failed" containment to be of panel type anyways
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    QVERIFY(m_corona->m_panelViews.contains(panelCont));
    QCOMPARE(panelCont->screen(), 0);
    QCOMPARE(m_corona->m_panelViews[panelCont]->screen(), qApp->primaryScreen());
}

void ShellTest::testSecondScreenInsertion()
{
    auto geom1 = QRect(1920, 0, 1920, 1080);
    auto name1 = QStringLiteral("DP-1");
    auto result1 = insertScreen(geom1, name1);

    auto geom2 = QRect(3840, 0, 1920, 1080);
    auto name2 = QStringLiteral("DP-2");
    auto result2 = insertScreen(geom2, name2);

    setScreenOrder({u"WL-1"_s, u"DP-1"_s, u"DP-2"_s}, true);

    QCOMPARE(qApp->screens().size(), 3);
    QCOMPARE(result1->geometry(), geom1);
    QCOMPARE(result1->name(), name1);

    QCOMPARE(result2->geometry(), geom2);
    QCOMPARE(result2->name(), name2);
}

void ShellTest::testScreenRemoval()
{
    // Create 2 new screens
    testSecondScreenInsertion();

    Plasma::Containment *cont0 = m_corona->containmentForScreen(0, m_corona->m_activityController->currentActivity(), QString());
    QVERIFY(cont0);
    QCOMPARE(cont0->screen(), 0);
    Plasma::Containment *cont1 = m_corona->containmentForScreen(1, m_corona->m_activityController->currentActivity(), QString());
    QVERIFY(cont1);
    QCOMPARE(cont1->screen(), 1);
    Plasma::Containment *cont2 = m_corona->containmentForScreen(2, m_corona->m_activityController->currentActivity(), QString());
    QVERIFY(cont2);
    QCOMPARE(cont2->screen(), 2);

    QCOMPARE(m_corona->m_panelViews.size(), 0);
    auto panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    m_corona->m_panelViews[panelCont]->moveToScreen(m_corona->m_screenPool->screenForId(2));
    QCOMPARE(panelCont->screen(), 2);
    QCOMPARE(m_corona->m_panelViews[panelCont]->screen(), m_corona->m_screenPool->screenForId(2));
    QCOMPARE(m_corona->m_panelViews.size(), 1);

    QSignalSpy removedSpy(m_corona, &ShellCorona::screenRemoved);

    // Remove outputs
    exec([this] {
        remove(output(2));
        remove(output(1));
    });

    QTRY_COMPARE(removedSpy.size(), 2);

    setScreenOrder({u"WL-1"_s}, false);

    QCOMPARE(m_corona->numScreens(), 1);
    QCOMPARE(qApp->screens().size(), 1);

    // the removed screens are what corona calls 1 and 2, 0 remains
    QCOMPARE(removedSpy.takeFirst().at(0).value<int>(), 2);
    QCOMPARE(removedSpy.takeFirst().at(0).value<int>(), 1);
    QCOMPARE(m_corona->m_desktopViewForScreen.count(), 1);
    // The only view remained is the one which was primary already
    QCOMPARE(cont0, m_corona->m_desktopViewForScreen[0]->containment());
    QCOMPARE(qApp->screens()[0]->geometry(), m_corona->m_desktopViewForScreen[0]->geometry());

    // Has the panelview been removed?
    QCOMPARE(m_corona->m_panelViews.size(), 0);

    bool cont1Found = false;
    bool cont2Found = false;
    // Search for the other two containments, should have screen() -1 and lastScreen 1 and 2
    for (auto *cont : m_corona->containments()) {
        if (cont == cont1) {
            cont1Found = true;
            QCOMPARE(cont->screen(), 1);
        } else if (cont == cont2) {
            cont2Found = true;
            QCOMPARE(cont->screen(), 2);
        }
    }
    QVERIFY(cont1Found);
    QVERIFY(cont2Found);
}

void ShellTest::testScreenRemovalBeforeAfterScreenOrderChanged()
{
    testSecondScreenInsertion();

    QPointer<DesktopView> view0 = m_corona->m_desktopViewForScreen[0];
    QPointer<QScreen> screen0 = view0->screenToFollow();
    QVERIFY(screen0);
    QCOMPARE(screen0->name(), u"WL-1"_s);

    QPointer<DesktopView> view1 = m_corona->m_desktopViewForScreen[1];
    QPointer<QScreen> screen1 = view1->screenToFollow();
    QVERIFY(screen1);
    QCOMPARE(screen1->name(), u"DP-1"_s);

    QPointer<DesktopView> view2 = m_corona->m_desktopViewForScreen[2];
    auto *screen2 = view2->screenToFollow();
    QVERIFY(screen2);
    QCOMPARE(screen2->name(), u"DP-2"_s);

    QSignalSpy removedSpy(m_corona, &ShellCorona::screenRemoved);
    QSignalSpy screenOrderChangedSpy(m_corona, &ShellCorona::screenOrderChanged);
    QSignalSpy screen1DeletedSpy(screen1, &QObject::destroyed);
    QSignalSpy view2DeletedSpy(view2, &QObject::destroyed);

    exec([this] {
        remove(output(1));
    });

    QTRY_COMPARE(removedSpy.size(), 1);
    QTRY_COMPARE(screen1DeletedSpy.size(), 1);

    setScreenOrder({u"WL-1"_s, u"DP-2"_s}, false);

    // When screenOrderChanged has finally arrived,
    // there are 2 screens managed by view0 and view1 respectively,
    // and view3 has been deleted
    QTRY_COMPARE(screenOrderChangedSpy.size(), 1);
    QTRY_COMPARE(view2DeletedSpy.size(), 1);

    QCOMPARE(m_corona->m_desktopViewForScreen.size(), 2);
    QCOMPARE(m_corona->m_desktopViewForScreen[0], view0);
    QCOMPARE(m_corona->m_desktopViewForScreen[1], view1);
}

void ShellTest::testScreenRemovalRecyclingViews()
{
    // Create 2 new screens
    testSecondScreenInsertion();

    Plasma::Containment *cont0 = m_corona->containmentForScreen(0, m_corona->m_activityController->currentActivity(), QString());
    QVERIFY(cont0);
    QCOMPARE(cont0->screen(), 0);
    Plasma::Containment *cont1 = m_corona->containmentForScreen(1, m_corona->m_activityController->currentActivity(), QString());
    QVERIFY(cont1);
    QCOMPARE(cont1->screen(), 1);
    Plasma::Containment *cont2 = m_corona->containmentForScreen(2, m_corona->m_activityController->currentActivity(), QString());
    QVERIFY(cont2);
    QCOMPARE(cont2->screen(), 2);

    auto *view0 = m_corona->m_desktopViewForScreen[0];
    auto screen0 = view0->screenToFollow();
    auto *view1 = m_corona->m_desktopViewForScreen[1];
    auto screen1 = view1->screenToFollow();
    auto *view2 = m_corona->m_desktopViewForScreen[2];
    auto screen2 = view2->screenToFollow();

    QSignalSpy view2DeletedSpy(view2, &DesktopView::destroyed);
    QSignalSpy screen1DeletedSpy(screen1, &DesktopView::destroyed);

    // Create a panel on screen 1
    QCOMPARE(m_corona->m_panelViews.size(), 0);
    auto panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    auto panelView = m_corona->m_panelViews[panelCont];
    panelView->moveToScreen(m_corona->m_screenPool->screenForId(1));
    QCOMPARE(panelCont->screen(), 1);
    QCOMPARE(panelView->screen(), m_corona->m_screenPool->screenForId(1));
    QCOMPARE(m_corona->m_panelViews.size(), 1);

    QSignalSpy removedSpy(m_corona, &ShellCorona::screenRemoved);

    // Remove output
    exec([this] {
        remove(output(1));
    });

    QTRY_COMPARE(removedSpy.size(), 1);

    setScreenOrder({u"WL-1"_s, u"DP-2"_s}, false);

    QTRY_COMPARE(view2DeletedSpy.count(), 1);
    QTRY_COMPARE(screen1DeletedSpy.count(), 1);

    QCOMPARE(m_corona->numScreens(), 2);
    QCOMPARE(qApp->screens().size(), 2);
    // the removed screens are what corona calls 1 and 2, 0 remains
    QCOMPARE(removedSpy.takeFirst().at(0).value<int>(), 2);
    QCOMPARE(m_corona->m_desktopViewForScreen.count(), 2);

    // Views for cont0 and cont1 remained, cont1 reassigned screen
    QCOMPARE(cont0, m_corona->m_desktopViewForScreen[0]->containment());
    QCOMPARE(cont1, m_corona->m_desktopViewForScreen[1]->containment());
    QCOMPARE(view0, m_corona->m_desktopViewForScreen[0]);
    QCOMPARE(view1, m_corona->m_desktopViewForScreen[1]);
    QCOMPARE(view0->screenToFollow(), screen0);
    QCOMPARE(view1->screenToFollow(), screen2);

    // The panel remained, moved to screen2
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    QCOMPARE(panelView->screenToFollow(), screen2);

    // Add DP-1 again, test that a view with cont2 inside is created
    insertScreen(QRect(1920, 0, 1920, 1080), QStringLiteral("DP-1"));

    setScreenOrder({u"WL-1"_s, u"DP-2"_s, u"DP-1"_s}, true);

    auto *newView2 = m_corona->m_desktopViewForScreen[2];
    QCOMPARE(m_corona->m_desktopViewForScreen.size(), 3);
    QCOMPARE(newView2->containment(), cont2);
}

void ShellTest::testReorderScreens_data()
{
    QTest::addColumn<QList<QRect>>("geometries");
    QTest::addColumn<QStringList>("orderBefore");
    QTest::addColumn<QStringList>("orderAfter");

    QTest::newRow("twoScreens") << QList<QRect>({{0, 0, 1920, 1080}, {1920, 0, 1920, 1080}}) << QStringList({u"WL-1"_s, u"DP-1"_s})
                                << QStringList({u"DP-1"_s, u"WL-1"_s});
    QTest::newRow("3screensReorder0_1") << QList<QRect>({{0, 0, 1920, 1080}, {1920, 0, 1920, 1080}, {3840, 0, 1920, 1080}})
                                        << QStringList({u"WL-1"_s, u"DP-1"_s, u"DP-2"_s}) << QStringList({u"DP-1"_s, u"WL-1"_s, u"DP-2"_s});
    QTest::newRow("3screensReorder2_3") << QList<QRect>({{0, 0, 1920, 1080}, {1920, 0, 1920, 1080}, {3840, 0, 1920, 1080}})
                                        << QStringList({u"WL-1"_s, u"DP-1"_s, u"DP-2"_s}) << QStringList({u"DP-1"_s, u"WL-1"_s, u"DP-2"_s});
    QTest::newRow("3screensShuffled") << QList<QRect>({{0, 0, 1920, 1080}, {1920, 0, 1920, 1080}, {3840, 0, 1920, 1080}})
                                      << QStringList({u"WL-1"_s, u"DP-1"_s, u"DP-2"_s}) << QStringList({u"DP-2"_s, u"DP-1"_s, u"WL-1"_s});
}

void ShellTest::testReorderScreens()
{
    QFETCH(QList<QRect>, geometries);
    QFETCH(QStringList, orderBefore);
    QFETCH(QStringList, orderAfter);

    QVERIFY(orderBefore.size() > 0);
    QCOMPARE(orderBefore.size(), geometries.size());
    QCOMPARE(orderBefore.size(), orderAfter.size());
    // At the beginning of the test there is always a default one
    QCOMPARE(orderBefore.first(), QStringLiteral("WL-1"));

    QHash<int, int> remapIndexes;

    for (int i = 0; i < orderBefore.size(); ++i) {
        const QString conn = orderBefore[i];
        remapIndexes[i] = orderAfter.indexOf(conn);
        // Verify that we have same connectors in orderBefore and orderAfter
        QVERIFY(remapIndexes[i] >= 0);
        if (conn != QStringLiteral("WL-1")) {
            insertScreen(geometries[i], conn);
        }
    }
    setScreenOrder(orderBefore, true);

    QList<DesktopView *> desktopViews;
    QList<PanelView *> panelViews;
    QList<Plasma::Containment *> desktopContainments;
    QList<Plasma::Containment *> panelContainments;
    QList<QScreen *> screens;

    for (int i = 0; i < orderBefore.size(); ++i) {
        auto *view = m_corona->m_desktopViewForScreen[i];
        desktopViews.append(view);

        desktopContainments.append(view->containment());
        screens.append(view->screenToFollow());

        QCOMPARE(view->screen()->name(), orderBefore[i]);
        QCOMPARE(view->containment()->screen(), i);
        QTRY_VERIFY(view->isExposed());

    }

    // Add a panel for each screen
    for (int i = 0; i < screens.size(); ++i) {
        QScreen *s = screens[i];
        auto panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
        // If the panel fails to load (on ci plasma-desktop isn't here) we want the "failed" containment to be of panel type anyways
        QVERIFY(m_corona->m_panelViews.contains(panelCont));
        QCOMPARE(panelCont->screen(), 0);
        m_corona->m_panelViews[panelCont]->moveToScreen(s);
        QCOMPARE(panelCont->screen(), i);
        panelViews.append(m_corona->m_panelViews[panelCont]);
        panelContainments.append(panelCont);
    }

    QSignalSpy coronaScreenOrderSpy(m_corona, &ShellCorona::screenOrderChanged);
    setScreenOrder(orderAfter, true);

    QTRY_COMPARE(coronaScreenOrderSpy.count(), 1);
    QList<QScreen *> qScreenOrderFormSignal = coronaScreenOrderSpy.takeFirst().at(0).value<QList<QScreen *>>();

    QCOMPARE(qScreenOrderFormSignal.size(), orderAfter.size());
    for (int i = 0; i < qScreenOrderFormSignal.size(); ++i) {
        QCOMPARE(qScreenOrderFormSignal[i]->name(), orderAfter[i]);
    }

    for (int i = 0; i < orderAfter.size(); ++i) {
        auto *view = m_corona->m_desktopViewForScreen[i];
        view->screenToFollow();
    }

    QList<DesktopView *> desktopViewsAfter;
    QList<PanelView *> panelViewsAfter;
    panelViewsAfter.resize(orderAfter.size());
    QList<Plasma::Containment *> desktopContainmentsAfter;
    QList<Plasma::Containment *> panelContainmentsAfter;
    panelContainmentsAfter.resize(orderAfter.size());
    QList<QScreen *> screensAfter;

    for (int i = 0; i < orderAfter.size(); ++i) {
        auto *view = m_corona->m_desktopViewForScreen[i];
        desktopViewsAfter.append(view);
        desktopContainmentsAfter.append(view->containment());
        screensAfter.append(view->screenToFollow());

        QCOMPARE(view->screenToFollow(), qScreenOrderFormSignal[i]);
        QCOMPARE(view->screenToFollow()->name(), orderAfter[i]);
        QCOMPARE(view->containment()->screen(), i);
    }

    {
        QSet<int> allScreenIds;
        for (int i = 0; i < orderAfter.size(); ++i) {
            allScreenIds.insert(i);
        }
        for (PanelView *v : m_corona->m_panelViews) {
            Plasma::Containment *cont = v->containment();
            QVERIFY(allScreenIds.contains(cont->screen()));
            panelViewsAfter[cont->screen()] = v;
            panelContainmentsAfter[cont->screen()] = cont;
            allScreenIds.remove(cont->screen());
        }
    }

    for (int i = 0; i < orderAfter.size(); ++i) {
        QCOMPARE(desktopViews[i], desktopViewsAfter[i]);
        QCOMPARE(panelViews[i], panelViewsAfter[i]);
        QCOMPARE(desktopContainments[i], desktopContainmentsAfter[i]);
        QCOMPARE(panelContainments[i], panelContainmentsAfter[i]);
        QCOMPARE(screens[i], screensAfter[remapIndexes[i]]);

        QCOMPARE(desktopViewsAfter[i]->screenToFollow(), screensAfter[i]);
        QCOMPARE(desktopViewsAfter[i]->screenToFollow(), screens[remapIndexes[i]]);
        QCOMPARE(panelViewsAfter[i]->screenToFollow(), screensAfter[i]);
        QCOMPARE(panelViewsAfter[i]->screenToFollow(), screens[remapIndexes[i]]);
    }
}

void ShellTest::testReorderContainments()
{
    // this tests assigning different screens to containments without the actual order changing
    // Add screens
    resetScreen();
    auto geom1 = QRect(1920, 0, 1920, 1080);
    auto name1 = QStringLiteral("DP-1");
    auto result1 = insertScreen(geom1, name1);

    auto geom2 = QRect(3840, 0, 1920, 1080);
    auto name2 = QStringLiteral("DP-2");
    auto result2 = insertScreen(geom2, name2);

    setScreenOrder({u"WL-1"_s, u"DP-1"_s, u"DP-2"_s}, true);

    QCOMPARE(qApp->screens().size(), 3);
    QCOMPARE(result1->geometry(), geom1);
    QCOMPARE(result1->name(), name1);

    QCOMPARE(result2->geometry(), geom2);
    QCOMPARE(result2->name(), name2);

    // Add panel
    QCOMPARE(m_corona->m_panelViews.size(), 0);
    auto panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    QCOMPARE(panelCont->pluginMetaData().pluginId(), QStringLiteral("org.kde.plasma.testpanel"));
    // If the panel fails to load (on ci plasma-desktop isn't here) we want the "failed" containment to be of panel type anyways
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    QVERIFY(m_corona->m_panelViews.contains(panelCont));
    QCOMPARE(panelCont->screen(), 0);
    QCOMPARE(m_corona->m_panelViews[panelCont]->screen(), qApp->primaryScreen());

    // Run the actual test
    QList<DesktopView *> desktopViews;
    QList<Plasma::Containment *> desktopContainments;
    QList<QScreen *> screens = m_corona->m_screenPool->screenOrder().toVector();
    QCOMPARE(screens.size(), 3);

    for (int i = 0; i < screens.size(); ++i) {
        auto *view = m_corona->m_desktopViewForScreen[i];
        desktopViews.append(view);
        desktopContainments.append(view->containment());

        QCOMPARE(view->screen(), screens[i]);
        QCOMPARE(view->containment()->screen(), i);
    }
    QCOMPARE(desktopViews.size(), 3);
    /*Disable the test on panels for now, as the fake containment we create here would be og NoContainment type
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    auto *panelView = m_corona->m_panelViews.values().first();
    auto panelContainment = panelView->containment();
    QCOMPARE(panelView->screen(), screens[0]);
    QCOMPARE(panelContainment->screen(), 0);

    // Move panel to screen 1
    m_corona->setScreenForContainment(panelContainment, 1);
    QCOMPARE(panelView->screen(), screens[1]);
    QCOMPARE(panelContainment->screen(), 1);
    */

    // Move containment at screen 0 to 1
    QCOMPARE(desktopContainments[0]->screen(), 0);
    QCOMPARE(desktopContainments[1]->screen(), 1);
    m_corona->setScreenForContainment(desktopContainments[0], 1);

    QCOMPARE(desktopContainments[0]->screen(), 1);
    QCOMPARE(desktopContainments[1]->screen(), 0);
    QCOMPARE(desktopViews[0]->screenToFollow(), screens[1]);
    QCOMPARE(desktopViews[1]->screenToFollow(), screens[0]);
}

void ShellTest::testPanelSizeModes()
{
    // Testing variables
    int thickness = 96;
    int lengthMax = 300;
    int lengthMin = lengthMax / 2;
    resetScreen();

    // Create a panel and prepare it for testing
    QCOMPARE(m_corona->m_panelViews.size(), 0);
    auto panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    // If the panel fails to load (on ci plasma-desktop isn't here) we want the "failed" containment to be of panel type anyways
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    QVERIFY(m_corona->m_panelViews.contains(panelCont));
    QCOMPARE(panelCont->screen(), 0);
    QCOMPARE(m_corona->m_panelViews[panelCont]->screen(), qApp->primaryScreen());

    auto panel = m_corona->m_panelViews[panelCont];

    QTRY_VERIFY(panel->isExposed());

    // Place panel at bottom edge of screen
    panel->containment()->setLocation(Plasma::Types::BottomEdge);
    QCOMPARE(panel->containment()->location(), Plasma::Types::BottomEdge);

    // Set panel thickness
    panel->setThickness(thickness);
    QCOMPARE(panel->thickness(), thickness);

    // Set panel lengths
    panel->setLengthMode(PanelView::FillAvailable);
    QTRY_COMPARE(panel->size(), QSize(panel->screen()->size().width(), thickness)); // Panel should be screen width

    panel->setLengthMode(PanelView::Custom);
    // QVERIFY(panelResizeSpy.wait());
    panel->setMaximumLength(lengthMax);
    panel->setMinimumLength(lengthMin);
    QCOMPARE(panel->maximumLength(), lengthMax); // Panel should be custom width
    QCOMPARE(panel->minimumLength(), lengthMin);
    QTRY_COMPARE(panel->size(), QSize(std::min(panel->length(), lengthMax), thickness)); // Panel should be screen width

    panel->setLengthMode(PanelView::FitContent);
    QTRY_COMPARE(panel->size(), QSize(800, thickness));

    // Test floating setting
    panel->setFloating(true);
    QVERIFY(panel->floating());
    QCOMPARE(panel->thickness(), thickness);

    panel->setFloating(false);
    QVERIFY(!panel->floating());
    QCOMPARE(panel->thickness(), thickness);

    // Set vertical panel
    panel->containment()->setLocation(Plasma::Types::LeftEdge);
    panel->containment()->setFormFactor(Plasma::Types::Vertical);
    QTRY_COMPARE(panel->size(), QSize(thickness, 800));
}

void ShellTest::testOutputOrderChanged()
{
    exec([this] {
        // Remove WL-1 screen
        remove(output(0));

        // Set screen order to non-existent DP-1
        outputOrder()->setList({u"DP-1"_s});
    });
    // Wait for the shell to disappear
    QTRY_VERIFY(m_corona->m_screenPool->screenOrder().empty());

    exec([this] {
        // Add WL-1 screen again
        OutputData data;
        data.mode.resolution = {1920, 1080};
        data.position = {0, 0};
        data.physicalSize = data.mode.physicalSizeForDpi(96);
        data.connector = u"WL-1"_s;
        add<Output>(data);

        // Set screen order to WL-1
        outputOrder()->setList({u"WL-1"_s});
    });
    // Wait for the shell to move to the WL-1 screen
    QTRY_COMPARE(m_corona->m_screenPool->screenOrder().size(), 1);
    QCOMPARE(m_corona->m_screenPool->screenForId(0)->name(), u"WL-1"_s);
}

QCOMPOSITOR_TEST_MAIN(ShellTest)

// A panel shown on all screens has a view with its own items on every screen and follows the screens.
void ShellTest::testPanelOnAllScreens()
{
    insertScreen(QRect(1920, 0, 1920, 1080), QStringLiteral("DP-1"));
    setScreenOrder({u"WL-1"_s, u"DP-1"_s}, true);
    QTRY_VERIFY(m_corona->isScreenUiReady(1));

    auto *panelCont = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
    QCOMPARE(panelCont->screen(), 0);
    PanelView *panel = m_corona->m_panelViews[panelCont];
    panel->setShowOnAllScreens(true);

    QTRY_COMPARE(m_corona->m_additionalPanelViews.count(panelCont), 1);
    PanelView *second = m_corona->m_additionalPanelViews.value(panelCont);
    QCOMPARE(second->screen(), m_corona->m_screenPool->screenForId(1));
    QCOMPARE(second->screenId(), 1);
    QVERIFY(second->showOnAllScreens());
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    QCOMPARE(panelCont->screen(), 0);

    // Same containment, but each view has its own items
    QCOMPARE(second->containment(), panelCont);
    QQuickItem *item = panel->containmentItem();
    QQuickItem *secondItem = second->containmentItem();
    QVERIFY(item);
    QVERIFY(secondItem);
    QVERIFY(item != secondItem);
    QCOMPARE(item->window(), panel);
    QCOMPARE(secondItem->window(), second);

    // Panel settings are shared
    panel->setThickness(60);
    QCOMPARE(second->thickness(), 60);
    second->setFloating(!second->floating());
    QCOMPARE(panel->floating(), second->floating());

    // A new screen gets a view too
    insertScreen(QRect(3840, 0, 1920, 1080), QStringLiteral("DP-2"));
    setScreenOrder({u"WL-1"_s, u"DP-1"_s, u"DP-2"_s}, true);
    QTRY_VERIFY(m_corona->isScreenUiReady(2));
    QTRY_COMPARE(m_corona->m_additionalPanelViews.count(panelCont), 2);
    QVERIFY(m_corona->m_additionalPanelViews.contains(panelCont, second));

    // Unplugging the panel's own screen keeps the panel on the others
    QSignalSpy removedSpy(m_corona, &ShellCorona::screenRemoved);
    exec([this] {
        remove(output(0));
    });
    QTRY_COMPARE(removedSpy.size(), 1);
    setScreenOrder({u"DP-1"_s, u"DP-2"_s}, false);
    QTRY_VERIFY(m_corona->m_panelViews.contains(panelCont));
    QCOMPARE(panelCont->screen(), 0);
    QTRY_COMPARE(m_corona->m_panelViews[panelCont]->screen(), m_corona->m_screenPool->screenForId(0));
    QTRY_COMPARE(m_corona->m_additionalPanelViews.count(panelCont), 1);
    QCOMPARE(m_corona->m_additionalPanelViews.value(panelCont)->screen(), m_corona->m_screenPool->screenForId(1));

    // Unchecking removes the views on the other screens
    m_corona->m_panelViews[panelCont]->setShowOnAllScreens(false);
    QTRY_VERIFY(!m_corona->m_additionalPanelViews.contains(panelCont));
    QCOMPARE(m_corona->m_panelViews.size(), 1);
    QCOMPARE(panelCont->screen(), 0);
}

// Opening the launcher by shortcut (as the Meta key does) must activate the launcher that belongs to
// the active screen, and must not crash when there are many containments. The segfault was caused by
// a comparator that was not a strict weak ordering: std::sort relies on it once it sorts more than a
// handful of elements, and the non-strict ordering was undefined behaviour (BUG: 527810).
void ShellTest::testActivateLauncherMenu()
{
    // Two screens; the mocked KWin (activeOutputName()) reports the first output, WL-1, as active.
    insertScreen(QRect(1920, 0, 1920, 1080), QStringLiteral("DP-1"));
    setScreenOrder({u"WL-1"_s, u"DP-1"_s}, true);
    QTRY_VERIFY(m_corona->isScreenUiReady(1));

    QCOMPARE(activeOutputName(), u"WL-1"_s);
    QVERIFY(m_corona->m_screenPool->idForName(u"WL-1"_s).has_value());
    QCOMPARE(*m_corona->m_screenPool->idForName(u"WL-1"_s), 0u);
    QVERIFY(m_corona->m_screenPool->idForName(u"DP-1"_s).has_value());
    QCOMPARE(*m_corona->m_screenPool->idForName(u"DP-1"_s), 1u);

    // Create the launcher that will end up on the other screen first (it is created on the active
    // screen and then moved), so that it gets a lower id. The two launchers on the active screen are
    // created afterwards and therefore have higher ids. The assertions below thus prove that the
    // active screen is the primary sort key (the lower-id launcher on the other screen loses) and
    // that among launchers on the same screen the lowest id wins.
    auto *otherLauncher = addTestPanel(QStringLiteral("org.kde.plasma.testlauncher"));
    QVERIFY(otherLauncher);
    m_corona->m_panelViews[otherLauncher]->moveToScreen(m_corona->m_screenPool->screenForId(1));
    QCOMPARE(otherLauncher->screen(), 1);

    auto *activeLauncher = addTestPanel(QStringLiteral("org.kde.plasma.testlauncher"));
    QVERIFY(activeLauncher);
    QCOMPARE(activeLauncher->screen(), 0);

    auto *activeLauncher2 = addTestPanel(QStringLiteral("org.kde.plasma.testlauncher"));
    QVERIFY(activeLauncher2);
    QCOMPARE(activeLauncher2->screen(), 0);

    QVERIFY(otherLauncher->id() < activeLauncher->id());
    QVERIFY(activeLauncher->id() < activeLauncher2->id());

    // Push the number of containments past the point where std::sort stops using insertion sort.
    // The old, non-strict comparator was undefined behaviour here and crashed; a strict weak
    // ordering must simply work, regardless of how many containments there are.
    const int desiredContainments = 32;
    int fillerCount = 0;
    while (m_corona->containments().size() < desiredContainments) {
        auto *filler = addTestPanel(QStringLiteral("org.kde.plasma.testpanel"));
        QVERIFY(filler);
        // Spread the fillers over both screens so the sort sees a mix of screens and types.
        if (fillerCount++ % 2 == 1) {
            m_corona->m_panelViews[filler]->moveToScreen(m_corona->m_screenPool->screenForId(1));
        }
    }
    QVERIFY(m_corona->containments().size() >= desiredContainments);

    QSignalSpy activeActivatedSpy(activeLauncher, &Plasma::Applet::activated);
    QSignalSpy activeActivated2Spy(activeLauncher2, &Plasma::Applet::activated);
    QSignalSpy otherActivatedSpy(otherLauncher, &Plasma::Applet::activated);

    // Same path the keyboard shortcut takes: the public slot queries KWin for the active output and
    // then runs the sorting, which is what used to crash.
    m_corona->activateLauncherMenu();

    QTRY_COMPARE(activeActivatedSpy.count(), 1);
    QCOMPARE(activeActivated2Spy.count(), 0);
    QCOMPARE(otherActivatedSpy.count(), 0);
}

#if USE_SCRIPTING
// A panel that a layout script adds, as the "Default Panel" template does, stays on the screen it was
// added to.
void ShellTest::testScriptPanelKeepsItsScreen()
{
    insertScreen(QRect(1920, 0, 1920, 1080), QStringLiteral("DP-1"));
    setScreenOrder({u"WL-1"_s, u"DP-1"_s}, true);
    QTRY_VERIFY(m_corona->isScreenUiReady(1));

    const auto panelsBefore = m_corona->m_panelViews.keys();
    m_activeOutputName = u"DP-1"_s;
    auto resetActiveOutput = qScopeGuard([this] {
        m_activeOutputName.clear();
    });
    QCOMPARE(m_corona->evaluateScript(u"var panel = new Panel(\"org.kde.plasma.testpanel\"); print(panel.screen)"_s), u"1"_s);

    const Plasma::Containment *panelCont = nullptr;
    for (auto it = m_corona->m_panelViews.constBegin(); it != m_corona->m_panelViews.constEnd(); ++it) {
        if (!panelsBefore.contains(it.key())) {
            panelCont = it.key();
        }
    }
    QVERIFY(panelCont);
    QCOMPARE(panelCont->screen(), 1);
    QCOMPARE(m_corona->m_panelViews[panelCont]->screen()->name(), u"DP-1"_s);
}
#endif

#include "shelltest.moc"
