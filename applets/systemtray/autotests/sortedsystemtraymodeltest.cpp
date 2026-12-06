/*
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <KConfigLoader>

#include "../sortedsystemtraymodel.h"
#include "../systemtraymodel.h"
#include "../systemtraysettings.h"
#include "mocktraymodel.h"

using namespace Qt::StringLiterals;

class SortedSystemTrayModelTest : public QObject
{
    Q_OBJECT
private:
    bool saveManualOrder(const QStringList &order);
    static QStringList itemIds(const QAbstractItemModel &model);

    QTemporaryDir *m_tempDir = nullptr;
    KConfigLoader *m_config = nullptr;

private Q_SLOTS:
    void init();
    void cleanup();

    void testDefaultOrder();
    void testDefaultOrderNotificationsFirst();
    void testCustomOrderMovesNotifications();
    void testCustomOrderNoDuplicates();
    void testCustomOrderWithDuplicateItemIds();
    void testUnlistedItemsFollowListedOnes();
    void testCustomOrderIgnoredWhenGrouped();
};

void SortedSystemTrayModelTest::init()
{
    m_tempDir = new QTemporaryDir();
    QVERIFY(m_tempDir->isValid());

    QFile schemaFile(QFINDTESTDATA("../main.xml"));
    m_config = new KConfigLoader(m_tempDir->filePath(u"systraysettingsrc"_s), &schemaFile);
    QVERIFY(m_config->findItemByName(u"manualIconOrder"_s));
    QVERIFY(m_config->findItemByName(u"iconOrder"_s));
}

void SortedSystemTrayModelTest::cleanup()
{
    delete m_config;
    m_config = nullptr;
    delete m_tempDir;
    m_tempDir = nullptr;
}

bool SortedSystemTrayModelTest::saveManualOrder(const QStringList &order)
{
    m_config->findItemByName(u"manualIconOrder"_s)->setProperty(true);
    m_config->findItemByName(u"iconOrder"_s)->setProperty(order);
    return m_config->save();
}

QStringList SortedSystemTrayModelTest::itemIds(const QAbstractItemModel &model)
{
    QStringList ids;
    for (int row = 0; row < model.rowCount(); ++row) {
        ids.append(model.index(row, 0).data(static_cast<int>(BaseModel::BaseRole::ItemId)).toString());
    }
    return ids;
}

void SortedSystemTrayModelTest::testDefaultOrder()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"hardware"_s, u"Hardware"_s},
        {u"zulu"_s, u"ApplicationStatus"_s},
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"unknown"_s, u"SomethingElse"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QCOMPARE(itemIds(proxy), (QStringList{u"unknown"_s, u"alpha"_s, u"zulu"_s, u"hardware"_s}));
}

void SortedSystemTrayModelTest::testDefaultOrderNotificationsFirst()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"org.kde.plasma.notifications"_s, u"SystemServices"_s},
        {u"unknown"_s, u"UnknownCategory"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QCOMPARE(itemIds(proxy), (QStringList{u"org.kde.plasma.notifications"_s, u"unknown"_s, u"alpha"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderMovesNotifications()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"org.kde.plasma.notifications"_s, u"SystemServices"_s},
        {u"unknown"_s, u"UnknownCategory"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QCOMPARE(itemIds(proxy), (QStringList{u"org.kde.plasma.notifications"_s, u"unknown"_s, u"alpha"_s}));
    QVERIFY(saveManualOrder({u"alpha"_s, u"org.kde.plasma.notifications"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"alpha"_s, u"org.kde.plasma.notifications"_s, u"unknown"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderNoDuplicates()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"a"_s, u"ApplicationStatus"_s},
        {u"b"_s, u"ApplicationStatus"_s},
        {u"c"_s, u"ApplicationStatus"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QVERIFY(saveManualOrder({u"c"_s, u"a"_s, u"b"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"c"_s, u"a"_s, u"b"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderWithDuplicateItemIds()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"foo"_s, u"ApplicationStatus"_s},
        {u"foo"_s, u"ApplicationStatus"_s},
        {u"bar"_s, u"ApplicationStatus"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QVERIFY(saveManualOrder({u"foo"_s, u"bar"_s, u"foo"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"foo"_s, u"bar"_s, u"foo"_s}));
    QCOMPARE(proxy.mapToSource(proxy.index(0, 0)).row(), 0);
    QCOMPARE(proxy.mapToSource(proxy.index(2, 0)).row(), 1);
}

void SortedSystemTrayModelTest::testUnlistedItemsFollowListedOnes()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"app"_s, u"ApplicationStatus"_s},
        {u"hardware"_s, u"Hardware"_s},
        {u"communications"_s, u"Communications"_s},
        {u"unknown"_s, u"UnknownCategory"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QVERIFY(saveManualOrder({u"hardware"_s, u"app"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"hardware"_s, u"app"_s, u"unknown"_s, u"communications"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderIgnoredWhenGrouped()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"a"_s, u"ApplicationStatus"_s},
        {u"b"_s, u"ApplicationStatus"_s},
        {u"c"_s, u"ApplicationStatus"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    m_config->findItemByName(u"iconOrder"_s)->setProperty(QStringList{u"c"_s, u"a"_s, u"b"_s});
    QVERIFY(m_config->save());
    QCOMPARE(itemIds(proxy), (QStringList{u"a"_s, u"b"_s, u"c"_s}));

    m_config->findItemByName(u"manualIconOrder"_s)->setProperty(true);
    QVERIFY(m_config->save());
    QCOMPARE(itemIds(proxy), (QStringList{u"c"_s, u"a"_s, u"b"_s}));

    m_config->findItemByName(u"manualIconOrder"_s)->setProperty(false);
    QVERIFY(m_config->save());
    QCOMPARE(itemIds(proxy), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
    QCOMPARE(settings.itemOrder(), (QStringList{u"c"_s, u"a"_s, u"b"_s}));
}

QTEST_MAIN(SortedSystemTrayModelTest)

#include "sortedsystemtraymodeltest.moc"
