/*
    SPDX-FileCopyrightText: 2022 Fushan Wen <qydwhotmail@gmail.com>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QConcatenateTablesProxyModel>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QRasterWindow>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <array>
#include <memory>

#include "abstracttasksmodel.h" // For enums
#include "startuptasksmodel.h"
#include "tasksmodel.h"
#include "waylandtasksmodel.h"
#include "windowtasksmodel.h"

using namespace Qt::StringLiterals;
using namespace TaskManager;

class TasksModelTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    /**
     * Test moving a launcher in the 'Task Manager' with "Keep launchers separate",
     * "Group by program name", "Launch in place"  and Manual sorting
     * @see https://bugs.kde.org/472524
     */
    void test_moveLauncherBug472524();

    /**
     * Task manager open entries jump around when pinned apps are moved
     * in the 'Task Manager' with "Keep launchers separate" option
     * unchecked
     * @see https://bugs.kde.org/444816
     */
    void test_moveBug444816();

    /**
     * Pinned apps with a preferred://[something] URI that resolves to nothing should be hidden
     *
     * @see https://bugs.kde.org/436667
     */
    void test_filterOutInvalidPreferredLaunchers();

    /**
     * Shared source models outlive earlier instances, are deleted with the last one,
     * and are recreated for the next instance.
     */
    void test_sharedModelLifetime();

    void test_activeTransientBecomesIndependent_data();
    void test_activeTransientBecomesIndependent();
};

void TasksModelTest::initTestCase()
{
    QGuiApplication::setQuitOnLastWindowClosed(false);
}

void TasksModelTest::test_moveLauncherBug472524()
{
    // Prepare two launchers and swap them
    TasksModel model;

    // Follow required settings in BUG 472524
    model.setSeparateLaunchers(true);
    model.setGroupMode(TasksModel::GroupApplications);
    model.setLaunchInPlace(true);
    model.setSortMode(TasksModel::SortManual);

    QSignalSpy rowInsertedSpy(&model, &TasksModel::rowsInserted);

    int rowCount = model.rowCount();
    QVERIFY(model.launcherList().empty());
    const QUrl launcherUrl = QUrl::fromLocalFile(QFINDTESTDATA("data/applications/GammaRay.desktop"));
    const QUrl launcherUrl2 = QUrl::fromLocalFile(QFINDTESTDATA("data/applications/org.kde.gwenview_importer.desktop"));
    model.setLauncherList(QStringList{launcherUrl.toString(), launcherUrl2.toString()});

    // Both launchers are added as expected
    QCOMPARE(model.launcherList().size(), 2);
    QCOMPARE(model.rowCount(), rowCount + 2);

    // The launchers are in the expected positions
    QCOMPARE(model.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("GammaRay"));
    QCOMPARE(model.index(1, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Gwenview Importer"));

    // Swap the first and second launcher
    QVERIFY(model.move(0, 1));
    QCoreApplication::processEvents();

    // The launchers are swapped
    QCOMPARE(model.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Gwenview Importer"));
    QCOMPARE(model.index(1, 0).data(Qt::DisplayRole).toString(), QStringLiteral("GammaRay"));
}

void TasksModelTest::test_moveBug444816()
{
    // Prepare launchers and running tasks
    TasksModel model;

    // Follow required settings in BUG 444816
    model.setGroupMode(TasksModel::GroupDisabled);
    model.setSeparateLaunchers(false);
    model.setSortMode(TasksModel::SortManual);

    QSignalSpy rowInsertedSpy(&model, &TasksModel::rowsInserted);

    int rowCount = model.rowCount();
    QVERIFY(model.launcherList().empty());
    const QUrl launcherUrl = QUrl::fromLocalFile(QFINDTESTDATA("data/applications/GammaRay.desktop"));
    model.setLauncherList(QStringList{launcherUrl.toString()});
    // A launcher is added as expected
    QCOMPARE(model.launcherList().size(), 1);
    QCOMPARE(++rowCount, model.rowCount());

    // Create two new windows
    QVariantMap firstWindowProperties;
    firstWindowProperties.insert(QStringLiteral("title"), QStringLiteral("__testwindow__firstwindow__"));
    QVariantMap secondWindowProperties;
    secondWindowProperties.insert(QStringLiteral("title"), QStringLiteral("__testwindow__secondwindow__"));
    QVariantMap initialProperties;
    initialProperties.insert(QStringLiteral("windowInitialProperties"), QVariantList{firstWindowProperties, secondWindowProperties});

    QQmlApplicationEngine engine;
    engine.setInitialProperties(initialProperties);
    const QString qmlFileName = QFINDTESTDATA("data/windows/ManyWindows.qml");
    engine.load(qmlFileName);

    // Make sure two new windows have been created
    for (int i = 0; i < initialProperties[QStringLiteral("windowInitialProperties")].toList().size(); ++i) {
        rowInsertedSpy.wait(1000);
    }
    QCOMPARE(++ ++rowCount, model.rowCount());

    // TasksModel now looks like: [Launcher] [...] [__testwindow__firstwindow__] [__testwindow__secondwindow__]
    // This test tries to move [Launcher] to the position between the two tasks
    int launcherRow = -1;
    for (int i = 0; i < model.rowCount(); ++i) {
        if (model.index(i, 0).data(AbstractTasksModel::IsLauncher).toBool()) {
            launcherRow = i;
            break;
        }
    }
    QVERIFY(launcherRow >= 0);

    int firstWindowRow = -1;
    for (int i = 0; i < model.rowCount(); ++i) {
        if (model.index(i, 0).data(Qt::DisplayRole).toString() == firstWindowProperties[QStringLiteral("title")]) {
            firstWindowRow = i;
            break;
        }
    }
    QVERIFY(firstWindowRow >= 0);

    qDebug() << "********* BEGIN Before *********";
    for (int i = 0; i < model.rowCount(); ++i) {
        qDebug() << i << model.index(i, 0).data(Qt::DisplayRole).toString();
    }
    qDebug() << "********* End Before *********";

    QVERIFY(model.move(launcherRow, firstWindowRow));
    QCoreApplication::processEvents();

    // Verify the order
    for (int i = 0; i < model.rowCount(); ++i) {
        if (model.index(i, 0).data(AbstractTasksModel::IsLauncher).toBool()) {
            launcherRow = i;
            break;
        }
    }
    for (int i = 0; i < model.rowCount(); ++i) {
        if (model.index(i, 0).data(Qt::DisplayRole).toString() == firstWindowProperties[QStringLiteral("title")]) {
            firstWindowRow = i;
            break;
        }
    }

    qDebug() << "********* BEGIN After *********";
    for (int i = 0; i < model.rowCount(); ++i) {
        qDebug() << i << model.index(i, 0).data(Qt::DisplayRole).toString();
    }
    qDebug() << "********* END After *********";

    QCOMPARE(firstWindowRow + 1, launcherRow);
}

void TasksModelTest::test_filterOutInvalidPreferredLaunchers()
{
    // Prepare launchers and running tasks
    TasksModel model;

    model.setLauncherList(QStringList{
        u"preferred://nonexistent"_s,
    });
    QCOMPARE(model.launcherList().size(), 0);

    const QUrl launcherUrl = QUrl::fromLocalFile(QFINDTESTDATA("data/applications/GammaRay.desktop"));
    model.setLauncherList(QStringList{
        u"preferred://nonexistent"_s,
        launcherUrl.toString(),
    });
    QCOMPARE(model.launcherList().size(), 1);
}

void TasksModelTest::test_sharedModelLifetime()
{
    // Declared first so it outlives every TasksModel below. The last instance
    // must be destroyed while a window keeps the shared model populated.
    QQmlApplicationEngine engine;
    const QString windowTitle = QStringLiteral("__testwindow__sharedmodellifetime__");
    const auto containsWindow = [&windowTitle](const TasksModel &model) {
        for (int row = 0; row < model.rowCount(); ++row) {
            if (model.index(row, 0).data(Qt::DisplayRole).toString() == windowTitle) {
                return true;
            }
        }
        return false;
    };

    const QUrl launcherUrl = QUrl::fromLocalFile(QFINDTESTDATA("data/applications/GammaRay.desktop"));
    auto firstModel = std::make_unique<TasksModel>();
    firstModel->setGroupMode(TasksModel::GroupDisabled);
    firstModel->setLauncherList(QStringList{launcherUrl.toString()});
    QCOMPARE(firstModel->launcherCount(), 1);

    QVariantMap windowProperties;
    windowProperties.insert(QStringLiteral("title"), windowTitle);
    QVariantMap initialProperties;
    initialProperties.insert(QStringLiteral("windowInitialProperties"), QVariantList{windowProperties});
    engine.setInitialProperties(initialProperties);
    engine.load(QFINDTESTDATA("data/windows/ManyWindows.qml"));
    QTRY_VERIFY(containsWindow(*firstModel));

    auto *firstConcatenateModel = firstModel->findChild<QConcatenateTablesProxyModel *>();
    QVERIFY(firstConcatenateModel);
    QCOMPARE(firstConcatenateModel->sourceModels().size(), 3);
    QVERIFY(qobject_cast<WindowTasksModel *>(firstConcatenateModel->sourceModels().at(0)));
    QVERIFY(qobject_cast<StartupTasksModel *>(firstConcatenateModel->sourceModels().at(1)));
    QPointer<QAbstractItemModel> windowTasksModel = firstConcatenateModel->sourceModels().at(0);
    QPointer<QAbstractItemModel> startupTasksModel = firstConcatenateModel->sourceModels().at(1);

    {
        TasksModel survivingModel;
        survivingModel.setGroupMode(TasksModel::GroupDisabled);
        survivingModel.setLauncherList(QStringList{launcherUrl.toString()});
        QCOMPARE(survivingModel.launcherCount(), 1);

        auto *survivingConcatenateModel = survivingModel.findChild<QConcatenateTablesProxyModel *>();
        QVERIFY(survivingConcatenateModel);
        QCOMPARE(survivingConcatenateModel->sourceModels().size(), 3);
        QCOMPARE(survivingConcatenateModel->sourceModels().at(0), windowTasksModel.data());
        QCOMPARE(survivingConcatenateModel->sourceModels().at(1), startupTasksModel.data());
        QVERIFY(containsWindow(survivingModel));

        firstModel.reset();
        QVERIFY(windowTasksModel);
        QVERIFY(startupTasksModel);
        QCOMPARE(survivingModel.launcherCount(), 1);
        QVERIFY(containsWindow(survivingModel));
    }

    QVERIFY(windowTasksModel.isNull());
    QVERIFY(startupTasksModel.isNull());

    TasksModel recreatedModel;
    recreatedModel.setGroupMode(TasksModel::GroupDisabled);
    auto *recreatedConcatenateModel = recreatedModel.findChild<QConcatenateTablesProxyModel *>();
    QVERIFY(recreatedConcatenateModel);
    QCOMPARE(recreatedConcatenateModel->sourceModels().size(), 2);
    QVERIFY(qobject_cast<WindowTasksModel *>(recreatedConcatenateModel->sourceModels().at(0)));
    QVERIFY(qobject_cast<StartupTasksModel *>(recreatedConcatenateModel->sourceModels().at(1)));
    QTRY_VERIFY(containsWindow(recreatedModel));
}

void TasksModelTest::test_activeTransientBecomesIndependent_data()
{
    QTest::addColumn<int>("transientDepth");
    QTest::newRow("parent") << 1;
    QTest::newRow("ancestor") << 2;
}

void TasksModelTest::test_activeTransientBecomesIndependent()
{
    QFETCH(int, transientDepth);

    WaylandTasksModel windows;
    TasksModel tasks;
    tasks.setGroupMode(TasksModel::GroupDisabled);
    const auto findWindow = [&windows](const QWindow &window) {
        return windows.match(windows.index(0, 0), Qt::DisplayRole, window.title()).value(0);
    };

    std::array<QRasterWindow, 3> chain;
    for (int i = 0; i <= transientDepth; ++i) {
        auto &window = chain[i];
        window.setTitle(u"__testwindow__transient_%1__"_s.arg(i));
        window.resize(200, 200);
        window.setTransientParent(i > 0 ? &chain[i - 1] : nullptr);
        window.show();
        QTRY_VERIFY(findWindow(window).isValid());
    }

    auto &first = chain.front();
    auto &parent = chain[transientDepth - 1];
    auto &child = chain[transientDepth];
    const QPersistentModelIndex firstIndex = findWindow(first);
    const QPersistentModelIndex parentIndex = findWindow(parent);
    const QPersistentModelIndex childIndex = findWindow(child);
    QTRY_COMPARE(qGuiApp->focusWindow(), &child);
    QTRY_VERIFY(firstIndex.data(AbstractTasksModel::IsActive).toBool());
    QTRY_COMPARE(tasks.activeTask().data().toString(), first.title());
    const auto lastActivated = firstIndex.data(AbstractTasksModel::LastActivated).toDateTime();
    QVERIFY(lastActivated.isValid());

    QSignalSpy focusChangedSpy(qGuiApp, &QGuiApplication::focusWindowChanged);
    QSignalSpy dataChangedSpy(&windows, &QAbstractItemModel::dataChanged);
    const auto notified = [&dataChangedSpy](const QModelIndex &index, int role) {
        return std::ranges::any_of(dataChangedSpy, [&index, role](const QList<QVariant> &change) {
            return change.at(0).value<QModelIndex>() == index && change.at(2).value<QList<int>>().contains(role);
        });
    };
    const auto windowIds = childIndex.data(AbstractTasksModel::WinIdList);

    // Hiding the immediate parent leaves the focused child mapped and independent.
    // With a nested transient, the former active leader stays in the model as well.
    parent.hide();
    QTRY_VERIFY(!parentIndex.isValid());
    QTRY_VERIFY(!childIndex.data(AbstractTasksModel::SkipTaskbar).toBool());
    QTRY_VERIFY(childIndex.data(AbstractTasksModel::IsActive).toBool());
    QCOMPARE(childIndex.data(AbstractTasksModel::WinIdList), windowIds);
    QCOMPARE(childIndex.data(AbstractTasksModel::LastActivated).toDateTime(), lastActivated);
    QTRY_COMPARE(tasks.activeTask().data().toString(), child.title());
    QVERIFY(notified(childIndex, AbstractTasksModel::IsActive));
    QVERIFY(notified(childIndex, AbstractTasksModel::LastActivated));
    if (transientDepth > 1) {
        QVERIFY(firstIndex.isValid());
        QVERIFY(!firstIndex.data(AbstractTasksModel::IsActive).toBool());
        QVERIFY(notified(firstIndex, AbstractTasksModel::IsActive));
    }
    QCOMPARE(qGuiApp->focusWindow(), &child);
    QVERIFY(child.isActive());
    QVERIFY(focusChangedSpy.isEmpty());
}

QTEST_MAIN(TasksModelTest)

#include "tasksmodeltest.moc"
