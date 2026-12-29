/*
    SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once

#include <memory>

#include <QAbstractListModel>
#include <QBindable>
#include <QClipboard>
#include <QDateTime>
#include <QPointer>
#include <QSqlDatabase>

#include "klipper_export.h"
#include "systemclipboard.h"

class KCoreConfigSkeleton;
class HistoryItem;
class UpdateDatabaseJob;
class URLGrabber;

class KLIPPER_EXPORT HistoryModel : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(bool clipboardHasPassword READ clipboardHasPassword NOTIFY hasPasswordChanged)
    Q_PROPERTY(bool selectionHasPassword READ selectionHasPassword NOTIFY hasPasswordChanged)

public:
    enum RoleType {
        HistoryItemConstPtrRole = Qt::UserRole,
        UuidRole,
        TypeRole,
        TypeIntRole,
        ImageUrlRole,
        ImageSizeRole,
        StarredRole,
        HasActionRole
    };
    Q_ENUM(RoleType)

    [[nodiscard]] static std::shared_ptr<HistoryModel> self();
    ~HistoryModel() override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QBindable<int> bindableStarredCount() const;
    bool removeRows(int row, int count, const QModelIndex &parent = QModelIndex()) override;
    QHash<int, QByteArray> roleNames() const override;

    /**
     * Remove (first) history item equal to item from history
     */
    bool remove(const QString &uuid);

    qsizetype maxSize() const;
    void setMaxSize(qsizetype size);

    /**
     * Clear history
     */
    void clear();
    void clearHistory();

    void clearHasPassword();

    /**
     * Empty both system buffers and their password state.
     */
    void clearBuffers();

    /**
     * Move the history in position pos to top
     */
    void moveToTop(const QString &uuid);
    void moveTopToBack();
    void moveBackToTop();

    int indexOf(const QString &uuid) const;
    int indexOf(const HistoryItem *item) const;

    /**
     * Traversal: Get first item
     */
    std::shared_ptr<const HistoryItem> first() const;

    /**
     * Inserts item into clipboard history top
     * if duplicate entry exist, the older duplicate is deleted.
     * The duplicate concept is "deep", so that two text string
     * are considered duplicate if identical.
     */
    bool insert(const QMimeData *mimeData, qreal timestamp = 0);
    bool insert(const QString &text);

    /**
     * @short Loads history from disk.
     * Inserts items into clipboard without any checks
     * Used when restoring a saved history and internally.
     * Don't use this unless you're reasonable the list
     * should be reset.
     */
    bool loadHistory();
    bool saveClipboardHistory();

    void loadSettings();

    int pendingJobs() const;

    [[nodiscard]] bool clipboardHasPassword() const;
    [[nodiscard]] bool selectionHasPassword() const;

    Q_INVOKABLE void clearPasswords();

    void setURLGrabber(URLGrabber *grabber);

Q_SIGNALS:
    void changed(bool isTop = false);

    void actionInvoked(const std::shared_ptr<const HistoryItem> &item);

    void selectionForAction(const std::shared_ptr<const HistoryItem> &item);

    void hasPasswordChanged();

private Q_SLOTS:
    /**
     * Check data in clipboard, and if it passes these checks,
     * store the data in the clipboard history.
     */
    void checkClipData(QClipboard::Mode mode, const QMimeData *data);

    void slotReceivedEmptyClipboard(QClipboard::Mode mode);

private:
    explicit HistoryModel();

    static KCoreConfigSkeleton *settings();

    void moveToTop(qsizetype row);

    static void saveToFile(QStringView dbFolder, const QByteArray &data, QStringView newUuid, QStringView dataUuid);

    void clearNonStarredHistory();

    void removeItemsOverLimit();

    /**
     * Check if the item is starred before removing
     * @param uuid The UUID of the item to check
     * @return true if the item is starred, false otherwise
     */
    bool isItemStarred(const QString &uuid) const;

    void setHasPassword(QClipboard::Mode mode, bool hasPassword);

    enum class Holding {
        APassword,
        NoPassword,
    };
    /** The system buffers that are either holding a password, or that have no password. */
    [[nodiscard]] SystemClipboard::SelectionMode buffersHolding(Holding holding) const;

    std::shared_ptr<SystemClipboard> m_clip;
    QList<std::shared_ptr<HistoryItem>> m_items;
    QPointer<URLGrabber> m_urlGrabber;
    Q_OBJECT_BINDABLE_PROPERTY_WITH_ARGS(HistoryModel, int, m_starredCount, 0)
    int m_pendingJobs = 0;
    QString m_dbFolder;
    QSqlDatabase m_db;
    qsizetype m_maxSize = 0;
    bool m_bSaveImages = false;
    bool m_bNoNullClipboard = true;
    bool m_bSaveSelection = false;
    bool m_bKeepContents = true;
    bool m_bSynchronize = false;
    bool m_bActionOnSelection = true;
    bool m_clipboardHasPassword = false;
    bool m_selectionHasPassword = false;

    friend class DeclarativeHistoryModel;
    friend class HistoryModelTest;
};
