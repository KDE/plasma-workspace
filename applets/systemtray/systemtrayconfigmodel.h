/*
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QAbstractListModel>
#include <QPersistentModelIndex>
#include <QPointer>
#include <qqmlregistration.h>

class SystemTrayConfigModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QAbstractItemModel *sourceModel READ sourceModel WRITE setSourceModel NOTIFY sourceModelChanged REQUIRED)
    Q_PROPERTY(QStringList order READ order WRITE setOrder NOTIFY orderChanged)
    Q_PROPERTY(bool groupedByCategory READ isGroupedByCategory WRITE setGroupedByCategory NOTIFY groupedByCategoryChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)

public:
    QAbstractItemModel *sourceModel() const;
    void setSourceModel(QAbstractItemModel *sourceModel);

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;

    QStringList order() const;
    void setOrder(const QStringList &order);
    bool isGroupedByCategory() const;
    void setGroupedByCategory(bool groupedByCategory);

    QString filterText() const;
    void setFilterText(const QString &filterText);

    Q_INVOKABLE void move(int from, int to);

Q_SIGNALS:
    void sourceModelChanged();
    void orderChanged();
    void groupedByCategoryChanged();
    void filterTextChanged();

private:
    QList<QPersistentModelIndex> sortedEntries(int excludeFirst = -1, int excludeLast = -1) const;
    QList<QPersistentModelIndex> buildRows(int excludeFirst = -1, int excludeLast = -1) const;
    void update(int excludeFirst = -1, int excludeLast = -1);
    void applyRows(const QList<QPersistentModelIndex> &rows);
    QStringList mergedOrder() const;

    QPointer<QAbstractItemModel> m_sourceModel;
    QList<QPersistentModelIndex> m_rows;
    QStringList m_order;
    bool m_groupedByCategory = true;
    QString m_filterText;
};
