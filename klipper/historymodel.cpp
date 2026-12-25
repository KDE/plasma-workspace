/*
    SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2024 Fushan Wen <qydwhotmail@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "historymodel.h"

#include <algorithm>
#include <chrono>
#include <zlib.h>

#include <QAction>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QMimeData>
#include <QSaveFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

#include <KConfigGroup>
#include <KGlobalAccel>
#include <KIO/DeleteJob>
#include <KLocalizedString>
#include <KMessageBox>
#include <KMessageDialog>

#include "config-klipper.h"
#include "historyitem.h"
#include "klipper_debug.h"
#include "klippersettings.h"
#include "systemclipboard.h"
#include "updateclipboardjob.h"
#include "urlgrabber.h"

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{
struct TransactionGuard {
    TransactionGuard(QSqlDatabase *db)
        : db(db)
        , inited(db->transaction())
    {
        if (!inited) {
            qCWarning(KLIPPER_LOG) << "A transaction didn't start:" << db->lastError().text();
        }
    }

    ~TransactionGuard()
    {
        if (!inited) {
            return;
        }
        if (!committed) {
            qCWarning(KLIPPER_LOG) << "Transaction failed:" << db->lastError().text();
            db->rollback();
        }
        db->commit();
    }

    bool exec(QSqlQuery &query)
    {
        if (!inited || !committed) {
            return false;
        }
        committed = query.exec();
        if (!committed) {
            qCWarning(KLIPPER_LOG).nospace().noquote() << "Query \"" << query.lastQuery() << "\" failed: " << query.lastError().text();
        }
        return committed;
    }

    bool exec(const QString &query)
    {
        QSqlQuery sqlQuery(query, *db);
        return exec(sqlQuery);
    }

    QSqlDatabase *db;
    bool inited = false;
    bool committed = true;
};

// Temporary function added in Plasma 6.8 and 6.9 in the second half of 2026
// TODO: Drop when we hit 7.0 or in 2032
// Only has effect once when users upgrade and then does nothing
void migrateSettings()
{
    KSharedConfig::Ptr plasmashellConfig = KSharedConfig::openConfig(u"plasmashellrc"_s);
    KConfigGroup plasmashellGeneral = plasmashellConfig->group(u"General"_s);
    KSharedConfig::Ptr klipperConfig = KlipperSettings::self()->sharedConfig();
    KConfigGroup general = klipperConfig->group(u"General"_s);
    // Klipper's shortcuts used to be registered as part of plasmashell
    KConfigGroup plasmashellShortcuts = KSharedConfig::openConfig(u"kglobalshortcutsrc"_s)->group(u"plasmashell"_s);
    const QStringList shortcutNames{u"clipboard_action"_s,
                                    u"clear-history"_s,
                                    u"repeat_action"_s,
                                    u"edit_clipboard"_s,
                                    u"show-barcode"_s,
                                    u"cycleNextAction"_s,
                                    u"cyclePrevAction"_s,
                                    u"show-on-mouse-pos"_s};
    const bool hasPlasmashellShortcuts = std::ranges::any_of(shortcutNames, [&plasmashellShortcuts](const QString &name) {
        return plasmashellShortcuts.hasKey(name);
    });
    const bool needsMigration = general.hasKey("IgnoreSelection") //
        || general.hasKey("IgnoreImages") //
        || general.hasKey("SelectionTextOnly") //
        || general.hasKey("ActionsInfoMessageShown") //
        || general.hasKey("Synchronize") //
        || hasPlasmashellShortcuts //
        || general.hasKey("URLGrabberEnabled") //
        || general.hasKey("ActionOnSelection") //
        || general.hasKey("TimeoutForActionPopups") //
        || plasmashellGeneral.hasKey("Number of Actions");
    if (!needsMigration) {
        return;
    }

    if (general.hasKey("URLGrabberEnabled")) {
        KlipperSettings::setURLGrabberEnabled(general.readEntry("URLGrabberEnabled", false));
        general.deleteEntry("URLGrabberEnabled");
    }
    if (general.hasKey("ActionOnSelection")) {
        KlipperSettings::setActionOnSelection(general.readEntry("ActionOnSelection", false));
        general.deleteEntry("ActionOnSelection");
    }
    if (general.hasKey("TimeoutForActionPopups")) {
        KlipperSettings::setTimeoutForActionPopups(general.readEntry("TimeoutForActionPopups", 8));
        general.deleteEntry("TimeoutForActionPopups");
    }
    if (general.hasKey("IgnoreSelection")) {
        KlipperSettings::setSaveSelection(!general.readEntry("IgnoreSelection", true));
        // Actions used to run on a selection only when selection was saved in the history
        KlipperSettings::setActionOnSelection(KlipperSettings::saveSelection() && KlipperSettings::uRLGrabberEnabled());
        general.deleteEntry("IgnoreSelection");
    }
    if (general.hasKey("IgnoreImages")) {
        KlipperSettings::setSaveImages(!general.readEntry("IgnoreImages", true));
        general.deleteEntry("IgnoreImages");
    }
    if (general.hasKey("SelectionTextOnly")) {
        general.deleteEntry("SelectionTextOnly");
    }
    if (general.hasKey("ActionsInfoMessageShown")) {
        general.deleteEntry("ActionsInfoMessageShown");
    }
    if (general.hasKey("Synchronize")) {
        general.deleteEntry("Synchronize");
    }
    KlipperSettings::self()->save();

    // Keyboard shortcuts
    for (const QString &name : shortcutNames) {
        if (!plasmashellShortcuts.hasKey(name)) {
            continue;
        }
        const QList<QKeySequence> keys = KGlobalAccel::self()->globalShortcut(u"plasmashell"_s, name);

        QAction oldAction;
        oldAction.setObjectName(name);
        oldAction.setProperty("componentName", u"plasmashell"_s);
        KGlobalAccel::self()->setShortcut(&oldAction, {}, KGlobalAccel::NoAutoloading);
        KGlobalAccel::self()->removeAllShortcuts(&oldAction);

        QAction action;
        action.setObjectName(name);
        action.setProperty("componentName", u"org.kde.klipper"_s);
        KGlobalAccel::self()->setShortcut(&action, keys, KGlobalAccel::NoAutoloading);
    }

    // Moving actions and commands from plasmashellrc to klipperrc
    if (!plasmashellGeneral.hasKey("Number of Actions")) {
        return;
    }

    KConfigGroup actions = klipperConfig->group(u"Actions"_s);
    // We use this because the old code used it and left unused groups behind,
    // so we cannot just loop over the groups, as it would bring deleted actions back
    const int actionCount = plasmashellGeneral.readEntry("Number of Actions", 0);
    // Moving actions
    for (int i = 0, newIndex = 0; i < actionCount; ++i) {
        const QString action = u"Action_%1"_s.arg(i);
        const KConfigGroup oldAction = plasmashellConfig->group(action);
        // In the unlikely case an action was deleted from config by hand, skip it
        if (!oldAction.exists()) {
            continue;
        }
        KConfigGroup newAction = actions.group(u"Action_%1"_s.arg(newIndex++));
        oldAction.copyTo(&newAction);
        // It was used to loop over the commands, but now we will loop over them directly
        newAction.deleteEntry("Number of commands");
        // Rename Regexp to Searchexp in anticipation of making regular expressions optional
        newAction.writeEntry("Searchexp", oldAction.readEntry("Regexp"));
        newAction.deleteEntry("Regexp");

        // Moving commands associated with an action
        const int commandCount = oldAction.readEntry("Number of commands", 0);
        for (int j = 0, newCommandIndex = 0; j < commandCount; ++j) {
            const KConfigGroup oldCommand = plasmashellConfig->group(action + u"/Command_%1"_s.arg(j));
            // In the unlikely case a command was deleted from config by hand, skip it
            if (!oldCommand.exists()) {
                continue;
            }
            KConfigGroup newCommand = newAction.group(u"Command_%1"_s.arg(newCommandIndex++));
            oldCommand.copyTo(&newCommand);
        }
    }
    // If for some arcane reason we could not save the new action config, do not delete the old yet
    if (!klipperConfig->sync()) {
        return;
    }

    const QStringList oldGroups = plasmashellConfig->groupList();
    for (const QString &group : oldGroups) {
        if (group.startsWith(u"Action_")) {
            plasmashellConfig->deleteGroup(group);
        }
    }
    // It was used to loop over the actions, but now we will loop over them directly
    plasmashellGeneral.deleteEntry("Number of Actions");
    plasmashellConfig->sync();
}

QString computeUuid(const QMimeData *data)
{
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (data->hasText()) {
        hash.addData(data->text().toUtf8());
    }
    if (data->hasUrls()) {
        for (const auto urls = data->urls(); const QUrl &url : urls) {
            hash.addData(url.toEncoded());
        }
    }
    if (data->hasImage()) {
        const auto image = data->imageData().value<QImage>();
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()));
    }
    return QString::fromLatin1(hash.result().toHex());
}

QString computeUuid(const QString &text)
{
    QMimeData data;
    data.setText(text);
    return computeUuid(&data);
}
}

std::shared_ptr<HistoryModel> HistoryModel::self()
{
    static std::weak_ptr<HistoryModel> instance;
    if (instance.expired()) {
        struct make_shared_enabler : public HistoryModel {
        };
        std::shared_ptr<HistoryModel> ptr = std::make_shared<make_shared_enabler>();
        instance = ptr;
        return ptr;
    }
    return instance.lock();
}

HistoryModel::HistoryModel()
    : QAbstractListModel(nullptr)
    , m_clip(SystemClipboard::self())
{
    if (!QSqlDatabase::isDriverAvailable(u"QSQLITE"_s)) {
        qCCritical(KLIPPER_LOG) << "SQLITE driver isn't available";
        return;
    }

    migrateSettings();
    loadSettings();
    if (!loadHistory()) [[unlikely]] {
        return;
    }

    // Only connect to this signal after loading the history, to avoid the action of loading triggering a save
    auto modelChanged = [this](const QModelIndex & /*parent*/, int first, int /*last*/) {
        changed(first == 0);
    };
    connect(this, &HistoryModel::rowsInserted, this, modelChanged);
    connect(this, &HistoryModel::rowsRemoved, this, modelChanged);
    connect(this,
            &HistoryModel::rowsMoved,
            this,
            [this](const QModelIndex & /*sourceParent*/, int sourceStart, int /*sourceEnd*/, const QModelIndex & /*destinationParent*/, int destinationRow) {
                Q_EMIT changed(sourceStart == 0 || destinationRow == 0);
            });
    connect(this, &HistoryModel::dataChanged, this, [this](const QModelIndex &topLeft, const QModelIndex &, const QList<int> &roles) {
        if (roles.contains(UuidRole)) { // Avoid overriding the current clipboard with async-loaded image data
            Q_EMIT changed(topLeft.row() == 0); // BUG 494031 the first item does not trigger rowsMoved
        }
    });
    connect(this, &HistoryModel::modelReset, this, [this] {
        Q_EMIT changed(true);
    });

    connect(this, &HistoryModel::changed, this, [this](bool isTop) {
        const SystemClipboard::SelectionMode buffersWithoutPassword = buffersHolding(Holding::NoPassword);
        // Nothing to restore into: both buffers hold a password, which is never in the history.
        if (buffersWithoutPassword == 0) {
            return;
        }

        if (m_items.empty()) {
            // The history is empty (user might have deleted the last history entry manually).
            // Empty the buffers too, except the ones holding a password.
            // Clearing the history explicitly does wipe passwords, in clear().
            m_clip->clear(buffersWithoutPassword);
            return;
        }
        if (!isTop) {
            return;
        }

        QSqlQuery query(m_db);
        query.prepare(u"UPDATE main SET last_used_time=? WHERE uuid='%1'"_s.arg(m_items[0]->uuid()));
        query.addBindValue(QDateTime::currentMSecsSinceEpoch() / 1000.0);
        if (query.exec()) {
            if (m_clip->isLocked(QClipboard::Selection) || m_clip->isLocked(QClipboard::Clipboard)) {
                return;
            }
            // Only restore buffers that did not contain passwords.
            m_clip->setMimeData(m_items[0], buffersWithoutPassword);
        }
    });

    connect(m_clip.get(), &SystemClipboard::newClipData, this, &HistoryModel::checkClipData);
}

HistoryModel::~HistoryModel()
{
    if (!m_bKeepContents) {
        m_db.close();
        QFile(m_db.databaseName()).remove();
        QDir(m_dbFolder + u"/data").removeRecursively();
    }
}

void HistoryModel::clear()
{
    if (!m_db.isOpen()) {
        return;
    }
    if (TransactionGuard transaction(&m_db); !transaction.exec(u"DELETE FROM main"_s) || !transaction.exec(u"DELETE FROM aux"_s)) {
        return;
    }
    QList<QUrl> deletedDataFolders;
    deletedDataFolders.reserve(m_items.size());
    std::ranges::transform(m_items, std::back_inserter(deletedDataFolders), [this](const auto &item) {
        return QUrl::fromLocalFile(m_dbFolder + u"/data/" + item->uuid() + u'/');
    });
    auto job = KIO::del(deletedDataFolders, KIO::HideProgressInfo);
    ++m_pendingJobs;
    connect(job, &KJob::finished, this, [this] {
        --m_pendingJobs;
    });
    QSqlQuery(u"VACUUM"_s, m_db).exec();
    if (!m_items.empty()) { // Is empty when m_bKeepContents is false
        beginResetModel();
        m_items.clear();
        m_starredCount = 0;
        endResetModel();
    }
    clearBuffers();
}

void HistoryModel::clearNonStarredHistory()
{
    if (!m_db.isOpen()) {
        return;
    }

    // Get UUIDs of all non-starred items
    QStringList nonStarredUuids;
    QSqlQuery query(m_db);
    query.exec(u"SELECT uuid FROM main WHERE starred = 0 OR starred IS NULL"_s);
    while (query.next()) {
        nonStarredUuids.append(query.value(0).toString());
    }

    if (nonStarredUuids.isEmpty()) {
        return; // No non-starred items to remove
    }

    // Delete non-starred items from database
    {
        TransactionGuard transaction(&m_db);
        QStringList quotedUuids;
        for (const QString &uuid : std::as_const(nonStarredUuids)) {
            quotedUuids.append(u'\'' + uuid + u'\'');
        }
        const QString uuidList = quotedUuids.join(u',');

        if (!transaction.exec(u"DELETE FROM main WHERE uuid IN (%1)"_s.arg(uuidList))) {
            return;
        }
        if (!transaction.exec(u"DELETE FROM aux WHERE uuid IN (%1)"_s.arg(uuidList))) {
            return;
        }
    }

    // Delete associated data folders
    QList<QUrl> deletedDataFolders;
    deletedDataFolders.reserve(nonStarredUuids.size());
    for (const QString &uuid : std::as_const(nonStarredUuids)) {
        deletedDataFolders.append(QUrl::fromLocalFile(m_dbFolder + u"/data/" + uuid + u'/'));
    }
    auto job = KIO::del(deletedDataFolders, KIO::HideProgressInfo);
    ++m_pendingJobs;
    connect(job, &KJob::finished, this, [this] {
        --m_pendingJobs;
    });

    // Clear system clipboard in case it contains passwords, BUG 516403.
    clearPasswords();

    // Remove items from the model that were deleted
    // We need to work backwards to maintain correct indices
    beginResetModel();
    for (qsizetype i = m_items.size() - 1; i >= 0; --i) {
        if (nonStarredUuids.contains(m_items[i]->uuid())) {
            m_items.removeAt(i);
        }
    }
    endResetModel();

    QSqlQuery(u"VACUUM"_s, m_db).exec();
}

void HistoryModel::clearHistory()
{
    // No starred items, show normal confirmation
    // TODO: Consider adding a "Reset 'Don't ask again' dialogs" button in Klipper settings
    // to help users recover from accidentally dismissed confirmations
    if (!KMessageBox::shouldBeShownContinue(QStringLiteral("klipperClearHistoryAskAgain"))) {
        clearNonStarredHistory();
        return;
    }

    auto *dialog = new KMessageDialog(KMessageDialog::WarningContinueCancel, i18n("Do you really want to clear and delete the entire clipboard history?"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setCaption(i18n("Clear Clipboard History"));
    dialog->setButtons(KStandardGuiItem::del(), KGuiItem(), KStandardGuiItem::cancel());
    dialog->setDontAskAgainText(i18nc("@option:check", "Do not ask again"));
    connect(dialog, &QDialog::finished, this, [this, dialog](int result) {
        if (result != KMessageDialog::PrimaryAction) {
            return; // User cancelled
        }
        if (dialog->isDontAskAgainChecked()) {
            KMessageBox::saveDontShowAgainContinue(QStringLiteral("klipperClearHistoryAskAgain"));
        }
        clearNonStarredHistory();
    });
    dialog->open();
}

void HistoryModel::clearHasPassword()
{
    setHasPassword(QClipboard::Clipboard, false);
    setHasPassword(QClipboard::Selection, false);
}

SystemClipboard::SelectionMode HistoryModel::buffersHolding(Holding holding) const
{
    const bool password = holding == Holding::APassword;
    return SystemClipboard::SelectionMode((m_clipboardHasPassword == password ? SystemClipboard::Clipboard : 0)
                                          | (m_selectionHasPassword == password ? SystemClipboard::Selection : 0));
}

void HistoryModel::clearPasswords()
{
    m_clip->clear(buffersHolding(Holding::APassword));
    clearHasPassword();
}

void HistoryModel::clearBuffers()
{
    m_clip->clear();
    clearHasPassword();
}

qsizetype HistoryModel::maxSize() const
{
    return m_maxSize;
}

void HistoryModel::setMaxSize(qsizetype size)
{
    if (m_maxSize == size) {
        return;
    }
    m_maxSize = size;
    if (m_items.size() > m_maxSize) {
        // Remove non-starred items from the end until we're within the size limit
        // or until no more non-starred items are available
        // TODO: Consider adding a separate maxStarredItems setting in the future
        // to prevent starred items from causing unlimited history growth
        qsizetype itemsToRemove = m_items.size() - m_maxSize;
        qsizetype removedCount = 0;

        for (qsizetype i = m_items.size() - 1; i >= 0 && removedCount < itemsToRemove; --i) {
            // Check if item is starred
            QSqlQuery query(m_db);
            query.prepare(u"SELECT starred FROM main WHERE uuid = ?"_s);
            query.addBindValue(m_items[i]->uuid());
            bool isStarred = false;
            if (query.exec() && query.isSelect() && query.next()) {
                isStarred = query.value(0).toBool();
            }

            if (!isStarred) {
                removeRow(i);
                removedCount++;
                // Note: After removeRow, indices shift, but since we're going backwards
                // and only removing from the current position, this is safe
            }
        }
        // If we couldn't remove enough non-starred items, the history may exceed maxSize
        // This is acceptable as starred items are protected
    }
}

int HistoryModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return m_items.size();
}

QBindable<int> HistoryModel::bindableStarredCount() const
{
    return &m_starredCount;
}

// Get the list of readable image mimetypes for a SQL query.
// The list can change during runtime and Klipper is a system service,
// so get again it each time you need it.
auto imageMimeTypesSqlList()
{
    const auto supportedMimeTypes = QImageReader::supportedMimeTypes();
    return supportedMimeTypes.empty() ? QByteArray{} : "'" % supportedMimeTypes.join("', '") % "'";
};

QVariant HistoryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size() || index.column() != 0) {
        return {};
    }

    Q_ASSERT_X(m_db.isOpen(), Q_FUNC_INFO, qPrintable(m_db.lastError().text()));
    const std::shared_ptr<HistoryItem> &item = m_items.at(index.row());

    constexpr QStringView selectImageQuery = u"SELECT data_uuid FROM aux WHERE uuid='%1' AND (mimetype IN (%2)) ORDER BY rowid ASC";

    switch (role) {
    case Qt::DisplayRole: {
        if (item->type() == HistoryItemType::Image) {
            QSqlQuery query(selectImageQuery.arg(item->uuid(), imageMimeTypesSqlList()), m_db);
            if (query.exec() && query.isSelect() && query.next()) {
                QSize size = QImageReader(QString(m_dbFolder + u"/data/" + item->uuid() + u'/' + query.value(0).toString())).size();
                return QString(u"▨ " + i18nc("@info:tooltip width x height", "%1x%2", QString::number(size.width()), QString::number(size.height())));
            }
        }
        return item->text();
    }
    case ImageUrlRole: {
        if (!(item->allTypes() & HistoryItemType::Image)) {
            return QUrl();
        }
        QSqlQuery query(selectImageQuery.arg(item->uuid(), imageMimeTypesSqlList()), m_db);
        if (query.exec() && query.isSelect() && query.next()) {
            return QUrl::fromLocalFile(m_dbFolder + u"/data/" + item->uuid() + u'/' + query.value(0).toString());
        }
        return QUrl();
    }
    case ImageSizeRole: {
        if (!(item->allTypes() & HistoryItemType::Image)) {
            return QSize();
        }
        QSqlQuery query(selectImageQuery.arg(item->uuid(), imageMimeTypesSqlList()), m_db);
        if (query.exec() && query.isSelect() && query.next()) {
            return QImageReader(m_dbFolder + u"/data/" + item->uuid() + u'/' + query.value(0).toString()).size();
        }
        return QSize();
    }
    case HistoryItemConstPtrRole:
        return QVariant::fromValue<HistoryItemConstPtr>(std::const_pointer_cast<const HistoryItem>(item));
    case UuidRole:
        return item->uuid();
    case TypeRole:
        return QVariant::fromValue<HistoryItemType>(item->type());
    case TypeIntRole:
        return int(item->type());
    case StarredRole:
        // TODO: Consider adding QHash<QString, bool> cache for starred status to avoid
        // frequent database queries if performance becomes an issue with large histories
        return isItemStarred(item->uuid());
    case HasActionRole:
        return m_urlGrabber && m_urlGrabber->hasMatchingActions(item);
    }
    return {};
}

bool HistoryModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    Q_ASSERT_X(m_db.isOpen(), Q_FUNC_INFO, qPrintable(m_db.lastError().text()));
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return false;
    }

    switch (auto &item = m_items[index.row()]; role) {
    case Qt::DisplayRole: {
        if (item->type() != HistoryItemType::Text || !value.canConvert<QString>()) [[unlikely]] {
            return false;
        }
        QString text = value.toString();
        if (text == item->text()) {
            return false;
        }
        QStringList mimetypes{u"text/plain"_s, u"text/plain;charset=utf-8"_s};
        QString newUuid = computeUuid(text);
        const int existingRow = indexOf(newUuid);
        if (existingRow >= 0) {
            if (isItemStarred(item->uuid())) {
                setData(this->index(existingRow), true, StarredRole);
            }
            if (!removeRow(index.row())) {
                return false;
            }
            moveToTop(newUuid);
            return true;
        }
        {
            TransactionGuard transaction(&m_db);
            {
                QSqlQuery query(m_db);
                query.prepare(u"UPDATE main SET (uuid, mimetypes, text)=(?, ?, ?) WHERE uuid='%1'"_s.arg(item->uuid()));
                query.addBindValue(newUuid);
                query.addBindValue(mimetypes.join(u','));
                query.addBindValue(text);
                // last_used_time is updated in the signal slot
                if (!transaction.exec(query) || !transaction.exec(u"DELETE FROM aux WHERE uuid='%1'"_s.arg(item->uuid()))) {
                    return false;
                }
            }

            for (const QString &mimetype : std::as_const(mimetypes)) {
                QSqlQuery query(m_db);
                query.prepare(u"INSERT INTO aux (uuid, mimetype, data_uuid) VALUES (?, ?, ?)"_s);
                query.addBindValue(newUuid);
                query.addBindValue(mimetype);
                query.addBindValue(newUuid);
                if (!transaction.exec(query)) {
                    return false;
                }
            }
        }

        KIO::del(QUrl::fromLocalFile(m_dbFolder + u"/data/" + item->uuid() + u'/'), KIO::HideProgressInfo);
        saveToFile(m_dbFolder, text.toUtf8(), newUuid, newUuid); // Must be synchronous so the clipboard can be updated immediately

        item = std::make_shared<HistoryItem>(std::move(newUuid), std::move(mimetypes), std::move(text));
        Q_EMIT dataChanged(index, index, {Qt::DisplayRole, UuidRole});
        moveToTop(item->uuid());
        return true;
    }
    case StarredRole: {
        bool newValue = value.toBool();
        if (newValue == isItemStarred(item->uuid())) {
            return false;
        }

        QSqlQuery query(m_db);
        // Use prepared statement for safety
        query.prepare(u"UPDATE main SET starred = ? WHERE uuid = ?"_s);
        query.addBindValue(newValue);
        query.addBindValue(item->uuid());

        if (query.exec()) {
            // Notify views that this specific role has changed for the item
            m_starredCount = m_starredCount + (newValue ? 1 : -1);
            Q_EMIT dataChanged(index, index, {StarredRole});
            return true;
        }
        // TODO: Add user feedback/notification when starring/unstarring fails
        // Currently users have no indication if the star operation was unsuccessful
        break;
    }
    }

    return false;
}

bool HistoryModel::removeRows(int row, int count, const QModelIndex &parent)
{
    if (parent.isValid()) {
        return false;
    }
    if (qsizetype(row + count) > m_items.size()) {
        return false;
    }

    auto first = std::next(m_items.cbegin(), row);
    auto last = std::next(m_items.cbegin(), row + count);
    const int newStarredCount = m_starredCount - std::accumulate(first, last, 0, [this](int count, const std::shared_ptr<HistoryItem> &item) {
                                    return isItemStarred(item->uuid()) ? (count + 1) : count;
                                });

    {
        TransactionGuard transaction(&m_db);
        QStringList uuidList;
        for (int i = 0; i < count; ++i) {
            uuidList.append(u'\'' + m_items[row + i]->uuid() + u'\'');
        }
        const QString uuids = uuidList.join(u',');
        if (!transaction.exec(u"DELETE FROM main WHERE uuid IN (%1)"_s.arg(uuids))) {
            return false;
        }
        if (!transaction.exec(u"DELETE FROM aux WHERE uuid IN (%1)"_s.arg(uuids))) {
            return false;
        }
    }

    QList<QUrl> deletedDataFolders;
    deletedDataFolders.reserve(count);
    for (int i = 0; i < count; ++i) {
        deletedDataFolders.append(QUrl::fromLocalFile(m_dbFolder + u"/data/" + m_items[row + i]->uuid() + u'/'));
    }
    auto job = KIO::del(deletedDataFolders, KIO::HideProgressInfo);
    ++m_pendingJobs;
    connect(job, &KJob::finished, this, [this] {
        --m_pendingJobs;
    });

    beginRemoveRows(QModelIndex(), row, row + count - 1);
    m_items.erase(first, last);
    m_starredCount = newStarredCount;
    endRemoveRows();
    return true;
}

bool HistoryModel::remove(const QString &uuid)
{
    if (indexOf(uuid) < 0) {
        return false;
    }

    // Non-starred items are removed without confirmation
    if (!isItemStarred(uuid)) {
        return removeRow(indexOf(uuid), QModelIndex());
    }

    // The user previously chose "Do not ask again", remove without confirmation
    if (!KMessageBox::shouldBeShownContinue(QStringLiteral("klipperRemoveStarredItemAskAgain"))) {
        const int index = indexOf(uuid);
        if (index < 0) {
            return false;
        }
        return removeRow(index, QModelIndex());
    }

    auto *dialog = new KMessageDialog(KMessageDialog::WarningContinueCancel, i18n("This item is starred. Do you really want to remove it from history?"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setCaption(i18n("Remove Starred Item"));
    dialog->setButtons(KStandardGuiItem::del(), KGuiItem(), KStandardGuiItem::cancel());
    dialog->setDontAskAgainText(i18nc("@option:check", "Do not ask again"));
    connect(dialog, &QDialog::finished, this, [this, uuid, dialog](int result) {
        if (result != KMessageDialog::PrimaryAction) {
            return; // User cancelled deletion
        }
        if (dialog->isDontAskAgainChecked()) {
            KMessageBox::saveDontShowAgainContinue(QStringLiteral("klipperRemoveStarredItemAskAgain"));
        }
        // The model may have changed while the dialog was open, re-look up the index
        const int index = indexOf(uuid);
        if (index < 0) {
            return;
        }
        removeRow(index, QModelIndex());
    });
    dialog->open();
    return true;
}

int HistoryModel::indexOf(const QString &uuid) const
{
    auto it = std::ranges::find_if(m_items, [&uuid](const auto &item) {
        return item->uuid() == uuid;
    });
    return it == m_items.cend() ? -1 : std::distance(m_items.cbegin(), it);
}

int HistoryModel::indexOf(const HistoryItem *item) const
{
    if (!item) [[unlikely]] {
        return -1;
    }
    return indexOf(item->uuid());
}

HistoryItemConstPtr HistoryModel::first() const
{
    if (m_items.empty()) {
        return {};
    }
    return m_items[0];
}

static QString textFromMimeData(const QMimeData *mimeData)
{
    if (!mimeData->hasUrls()) {
        return mimeData->text();
    }

    QStringList urlText;
    for (const QList<QUrl> urls = mimeData->urls(); const QUrl &url : urls) {
        urlText.append(url.toString(QUrl::FullyEncoded));
    }
    return urlText.join(u' ');
}

bool HistoryModel::insert(const QMimeData *mimeData, qreal timestamp)
{
    if (m_maxSize == 0) {
        // special case - cannot insert any items
        return false;
    }
    QString uuid = computeUuid(mimeData);
    if (uuid.size() != 40 /*SHA1*/) [[unlikely]] {
        return false;
    }
    if (const int existingItemIndex = indexOf(uuid); existingItemIndex >= 0) {
        // move to top
        moveToTop(existingItemIndex);
        return true;
    }

    QStringList formats = mimeData->formats();
    if (formats.empty() || formats.size() > 50) [[unlikely]] {
        return false;
    }

    const QString text = textFromMimeData(mimeData);
    auto item = std::make_shared<HistoryItem>(uuid, formats, text);
    auto updateJob = UpdateDatabaseJob::updateClipboard(this, &m_db, m_dbFolder, uuid, text, mimeData, timestamp);
    if (item->type() == HistoryItemType::Image) {
        connect(updateJob, &KJob::finished, this, [this, uuid](KJob *job) {
            if (job->error()) {
                return;
            }
            if (int row = indexOf(uuid); row >= 0) {
                Q_EMIT dataChanged(index(row), index(row), {Qt::DisplayRole, ImageUrlRole, ImageSizeRole});
            }
        });
    }

    beginInsertRows(QModelIndex(), 0, 0);
    m_items.prepend(std::move(item));
    endInsertRows();

    // BUG 417590: Remove only after an item is inserted to avoid clearing clipboard
    if (m_items.size() > m_maxSize) {
        // Find the first non-starred item from the end to remove, skipping starred items
        int itemToRemove = -1;
        for (qsizetype i = m_items.size() - 1; i >= 0; --i) {
            // Check if item is starred
            QSqlQuery query(m_db);
            query.prepare(u"SELECT starred FROM main WHERE uuid = ?"_s);
            query.addBindValue(m_items[i]->uuid());
            bool isStarred = false;
            if (query.exec() && query.isSelect() && query.next()) {
                isStarred = query.value(0).toBool();
            }

            if (!isStarred) {
                itemToRemove = i;
                break;
            }
        }

        if (itemToRemove >= 0) {
            removeRow(itemToRemove);
        }
        // If no non-starred items found, we don't remove anything
        // This means starred items can cause the history to exceed maxSize
        // TODO: Consider implementing a separate starred item limit or warning mechanism
    }

    ++m_pendingJobs;
    connect(updateJob, &KJob::finished, this, [this] {
        --m_pendingJobs;
    });
    updateJob->start();

    return true;
}

bool HistoryModel::insert(const QString &text)
{
    auto data = std::make_unique<QMimeData>();
    data->setText(text);
    return insert(data.get());
}

bool HistoryModel::loadHistory()
{
    constexpr const char *failedLoadWarning = "Failed to load history resource. Clipboard history cannot be read.";
    // don't use "appdata", klipper is also a kicker applet
    if (qEnvironmentVariableIsSet("KLIPPER_DATABASE")) {
        m_dbFolder = QFileInfo(qEnvironmentVariable("KLIPPER_DATABASE")).absoluteDir().absolutePath();
    } else {
        m_dbFolder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/klipper";
    }
    QDir dataDir(m_dbFolder + u"/data");
    dataDir.mkpath(dataDir.absolutePath());

    // Try to reuse the previous connection
    m_db = QSqlDatabase::database(u"klipper"_s);
    if (!m_db.isValid()) [[likely]] {
        m_db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"klipper"_s);
        m_db.setHostName(u"localhost"_s);
        if (qEnvironmentVariableIsSet("KLIPPER_DATABASE")) {
            m_db.setDatabaseName(qEnvironmentVariable("KLIPPER_DATABASE"));
        } else {
            m_db.setDatabaseName(m_dbFolder + u"/history3.sqlite");
        }
    }
    if (!m_db.isOpen() && !m_db.open()) {
        qCWarning(KLIPPER_LOG) << failedLoadWarning << m_db.lastError().text();
        return false;
    }

    QSqlQuery query(m_db);
    query.exec(u"PRAGMA journal_mode=WAL"_s);
    // The main table only stores text data
    query.exec(
        u"CREATE TABLE IF NOT EXISTS main (uuid char(40) PRIMARY KEY, added_time REAL NOT NULL CHECK (added_time > 0), last_used_time REAL CHECK (last_used_time > 0), mimetypes TEXT NOT NULL, text NTEXT, starred BOOLEAN)"_s);
    // The aux table stores data index
    query.exec(u"CREATE TABLE IF NOT EXISTS aux (uuid char(40) NOT NULL, mimetype TEXT NOT NULL, data_uuid char(40) NOT NULL, PRIMARY KEY (uuid, mimetype))"_s);
    // Save the latest version number
    query.exec(u"CREATE TABLE IF NOT EXISTS version (db_version INT NOT NULL)"_s);
    constexpr int currentDBVersion = 3;
    if (query.exec(u"SELECT db_version FROM version"_s) && query.isSelect() && query.next() /* has a record */) {
        if (query.value(0).toInt() != currentDBVersion) {
            return false;
        }
    } else if (!query.exec(u"INSERT INTO version (db_version) VALUES (%1)"_s.arg(QString::number(currentDBVersion)))) {
        qCWarning(KLIPPER_LOG) << failedLoadWarning << m_db.lastError().text();
        return false;
    }

    if (!m_bKeepContents) {
        QSqlQuery clearQuery(m_db);
        clearQuery.exec(u"DELETE FROM main"_s);
        clearQuery.exec(u"DELETE FROM aux"_s);
        clearQuery.exec(u"VACUUM"_s);
        if (dataDir.exists()) {
            dataDir.removeRecursively();
            dataDir.mkpath(dataDir.absolutePath());
        }
    }

    if (m_maxSize == 0) {
        return true;
    }

    // The last row is either items.size() - 1 or m_maxSize - 1.
    decltype(m_items) items;
    int starredCount = 0;
    if (query.exec(u"SELECT * FROM main ORDER BY last_used_time DESC, added_time DESC LIMIT %1"_s.arg(QString::number(m_maxSize))) && query.isSelect()) {
        items.reserve(std::max(query.size(), 1));
        while (query.next()) {
            if (HistoryItemPtr item = HistoryItem::create(query)) {
                items.emplace_back(std::move(item));
                starredCount += query.value(u"starred"_s).toBool() ? 1 : 0;
            }
        }
    }

    if (items.empty()) {
        // special case - nothing to insert
        return true;
    }

    beginResetModel();
    m_items = std::move(items);
    m_starredCount = starredCount;
    endResetModel();

    m_clip->setMimeData(m_items[0], SystemClipboard::SelectionMode(SystemClipboard::Clipboard | SystemClipboard::Selection));

    return true;
}

bool HistoryModel::saveClipboardHistory()
{
    QSqlQuery query(u"PRAGMA wal_checkpoint"_s, m_db);
    return query.exec();
}

void HistoryModel::loadSettings()
{
    setMaxSize(KlipperSettings::maxClipItems());
    m_bSaveImages = KlipperSettings::saveImages();
    m_bNoNullClipboard = KlipperSettings::preventEmptyClipboard();
    m_bSaveSelection = KlipperSettings::saveSelection();
    m_bKeepContents = KlipperSettings::keepClipboardContents();
    m_bSynchronize = KlipperSettings::syncClipboards();
    m_bActionOnSelection = KlipperSettings::actionOnSelection();

    if (m_bNoNullClipboard) {
        connect(m_clip.get(), &SystemClipboard::receivedEmptyClipboard, this, &HistoryModel::slotReceivedEmptyClipboard, Qt::UniqueConnection);
    } else {
        disconnect(m_clip.get(), &SystemClipboard::receivedEmptyClipboard, this, &HistoryModel::slotReceivedEmptyClipboard);
    }

    // BUG: 142882
    // Security: If user has save clipboard turned off, old data should be deleted from disk
    if (!m_bKeepContents) {
        clear();
    }
}

int HistoryModel::pendingJobs() const
{
    return m_pendingJobs;
}

void HistoryModel::moveToTop(const QString &uuid)
{
    const int existingItemIndex = indexOf(uuid);
    if (existingItemIndex < 0) {
        return;
    }
    clearHasPassword();
    moveToTop(existingItemIndex);
}

KCoreConfigSkeleton *HistoryModel::settings()
{
    return KlipperSettings::self();
}

void HistoryModel::moveToTop(qsizetype row)
{
    if (row >= m_items.size()) [[unlikely]] {
        Q_ASSERT_X(false, Q_FUNC_INFO, std::to_string(row).c_str());
        return;
    }
    if (row == 0) {
        // The item is already at the top, but it still may be not be set as the actual clipboard
        // contents, normally this happens if the item is only in the mouse primary selection but
        // not in the Ctrl+V clipboard, or if the current contents are not saved in the history.
        Q_EMIT changed(true);
        return;
    }
    beginMoveRows(QModelIndex(), row, row, QModelIndex(), 0);
    m_items.move(row, 0);
    endMoveRows();
}

void HistoryModel::saveToFile(QStringView dbFolder, const QByteArray &data, QStringView newUuid, QStringView dataUuid)
{
    const QString folderPath = dbFolder + u"/data/" + newUuid;
    QDir().mkpath(folderPath);
    QSaveFile file(folderPath + u'/' + dataUuid);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(KLIPPER_LOG) << file.errorString() << folderPath;
        return;
    }
    file.write(data);
    file.commit();
}

void HistoryModel::moveTopToBack()
{
    if (m_items.size() < 2) {
        return;
    }
    clearHasPassword();
    beginMoveRows(QModelIndex(), 0, 0, QModelIndex(), m_items.size());
    auto item = m_items.takeFirst();
    m_items.append(item);
    endMoveRows();
}

void HistoryModel::moveBackToTop()
{
    clearHasPassword();
    moveToTop(m_items.size() - 1);
}

QHash<int, QByteArray> HistoryModel::roleNames() const
{
    QHash<int, QByteArray> hash;
    hash.insert(Qt::DisplayRole, QByteArrayLiteral("display"));
    hash.insert(ImageUrlRole, QByteArrayLiteral("decoration"));
    hash.insert(ImageSizeRole, QByteArrayLiteral("imageSize"));
    hash.insert(UuidRole, QByteArrayLiteral("uuid"));
    hash.insert(TypeIntRole, QByteArrayLiteral("type"));
    hash.insert(StarredRole, QByteArrayLiteral("starred"));
    hash.insert(HasActionRole, QByteArrayLiteral("hasAction"));
    return hash;
}

void HistoryModel::checkClipData(QClipboard::Mode mode, const QMimeData *data)
{
    Q_ASSERT(m_clip->isLocked(QClipboard::Selection) || m_clip->isLocked(QClipboard::Clipboard));

    // this must be below the "bNoNullClipboard" handling code!
    // XXX: I want a better handling of selection/clipboard in general.
    // XXX: Order sensitive code. Must die.
    const bool isPassword = data->data(QStringLiteral("x-kde-passwordManagerHint")) == QByteArrayView("secret");
    const bool selectionMode = mode == QClipboard::Selection;
    if (isPassword) {
        // A password stays out of the history, but keeping the buffers the same is still the user's choice.
        setHasPassword(mode, true);
        if (m_bSynchronize) {
            m_clip->setMimeData(data,
                                selectionMode ? SystemClipboard::Clipboard : SystemClipboard::Selection,
                                SystemClipboard::ClipboardUpdateReason::SyncSelection);
            setHasPassword(selectionMode ? QClipboard::Clipboard : QClipboard::Selection, true);
        }
        return;
    }
    setHasPassword(mode, false);

    if (selectionMode && !m_bSaveSelection) {
        // Even when selection is not saved, we are configured to sync it
        if (m_bSynchronize) {
            m_clip->setMimeData(data, SystemClipboard::Clipboard, SystemClipboard::ClipboardUpdateReason::SyncSelection);
            // Both buffers were updated with something that is not password, so clear the flag.
            clearHasPassword();
        }
        if (m_bActionOnSelection) {
            Q_EMIT selectionForAction(std::make_shared<HistoryItem>(computeUuid(data), data->formats(), textFromMimeData(data)));
        }
        return;
    }

    if (!m_bSaveImages && data->hasImage() && !data->hasText() /*BUG 491488*/ && !data->hasFormat(QStringLiteral("x-kde-force-image-copy"))) {
        return;
    }

    if (insert(data)) [[likely]] {
        qCDebug(KLIPPER_LOG) << "Synchronize?" << m_bSynchronize;
        if (m_bSynchronize) { // applyClipChanges can return nullptr
            m_clip->setMimeData(data,
                                mode == QClipboard::Selection ? SystemClipboard::Clipboard : SystemClipboard::Selection,
                                SystemClipboard::ClipboardUpdateReason::SyncSelection);
            // Both buffers were updated with something that is not password, so clear the flag.
            clearHasPassword();
        }
    }
}

void HistoryModel::slotReceivedEmptyClipboard(QClipboard::Mode mode)
{
    Q_ASSERT(m_bNoNullClipboard);
    if (auto top = first()) {
        // keep old clipboard after someone set it to null
        qCDebug(KLIPPER_LOG) << "Resetting clipboard (Prevent empty clipboard)";
        m_clip->setMimeData(top,
                            mode == QClipboard::Selection ? SystemClipboard::Selection : SystemClipboard::Clipboard,
                            SystemClipboard::ClipboardUpdateReason::PreventEmptyClipboard);
    }
    setHasPassword(mode, false);
}

bool HistoryModel::isItemStarred(const QString &uuid) const
{
    QSqlQuery query(m_db);
    query.prepare(u"SELECT starred FROM main WHERE uuid = ?"_s);
    query.addBindValue(uuid);
    if (query.exec() && query.isSelect() && query.next()) {
        return query.value(0).toBool();
    }
    return false;
}

bool HistoryModel::clipboardHasPassword() const
{
    return m_clipboardHasPassword;
}

bool HistoryModel::selectionHasPassword() const
{
    return m_selectionHasPassword;
}

void HistoryModel::setHasPassword(QClipboard::Mode mode, bool hasPassword)
{
    bool &flag = mode == QClipboard::Selection ? m_selectionHasPassword : m_clipboardHasPassword;
    if (flag == hasPassword) {
        return;
    }

    flag = hasPassword;
    Q_EMIT hasPasswordChanged();
}

void HistoryModel::setURLGrabber(URLGrabber *grabber)
{
    m_urlGrabber = grabber;
}

#include "moc_historymodel.cpp"
