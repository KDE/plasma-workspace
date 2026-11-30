/*
    SPDX-FileCopyrightText: 2019 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "gridlayoutmanager.h"
#include "appletslayout.h"
#include "containmentlayoutmanager_debug.h"

#include <cmath>

GridLayoutManager::GridLayoutManager(AppletsLayout *layout)
    : AbstractLayoutManager(layout)
{
}

GridLayoutManager::~GridLayoutManager() = default;

QString GridLayoutManager::serializeLayout() const
{
    QString result;

    for (auto *item : layout()->childItems()) {
        auto *itemCont = qobject_cast<ItemContainer *>(item);
        if (itemCont && itemCont != layout()->placeHolder()) {
            if (!ItemContainer::hasValidGeometry(itemCont->x(), itemCont->y(), itemCont->width(), itemCont->height(), itemCont->rotation())) {
                continue;
            }
            result += itemCont->key() + QLatin1Char(':') + QString::number(itemCont->x()) + QLatin1Char(',') + QString::number(itemCont->y()) + QLatin1Char(',')
                + QString::number(itemCont->width()) + QLatin1Char(',') + QString::number(itemCont->height()) + QLatin1Char(',')
                + QString::number(itemCont->rotation()) + QLatin1Char(';');
        }
    }

    return result;
}

void GridLayoutManager::parseLayout(const QString &savedLayout)
{
    m_parsedConfig.clear();
    const QStringList itemsConfigs = savedLayout.split(QLatin1Char(';'));

    for (const auto &itemString : itemsConfigs) {
        QStringList itemConfig = itemString.split(QLatin1Char(':'));
        if (itemConfig.count() != 2) {
            continue;
        }

        QString id = itemConfig[0];
        QStringList itemGeom = itemConfig[1].split(QLatin1Char(','));
        if (itemGeom.count() != 5) {
            continue;
        }

        const qreal gx = itemGeom[0].toDouble();
        const qreal gy = itemGeom[1].toDouble();
        const qreal gwidth = itemGeom[2].toDouble();
        const qreal gheight = itemGeom[3].toDouble();
        const qreal grotation = itemGeom[4].toDouble();
        if (!ItemContainer::hasValidGeometry(gx, gy, gwidth, gheight, grotation)) {
            continue;
        }
        m_parsedConfig[id] = {gx, gy, gwidth, gheight, grotation};
    }
}

bool GridLayoutManager::itemIsManaged(ItemContainer *item)
{
    return m_pointsForItem.contains(item);
}

inline void maintainItemEdgeAlignment(ItemContainer *item, const QRectF &newRect, const QRectF &oldRect)
{
    const qreal leftDist = item->x() - oldRect.x();
    const qreal hCenterDist = item->x() + item->width() / 2 - oldRect.center().x();
    const qreal rightDist = oldRect.right() - item->x() - item->width();

    qreal hMin = qMin(qMin(qAbs(leftDist), qAbs(hCenterDist)), qAbs(rightDist));
    if (qFuzzyCompare(hMin, qAbs(leftDist))) {
        // Right alignment, do nothing
    } else if (qFuzzyCompare(hMin, qAbs(hCenterDist))) {
        item->setX(newRect.center().x() - item->width() / 2 + hCenterDist);
    } else if (qFuzzyCompare(hMin, qAbs(rightDist))) {
        item->setX(newRect.right() - item->width() - rightDist);
    }

    const qreal topDist = item->y() - oldRect.y();
    const qreal vCenterDist = item->y() + item->height() / 2 - oldRect.center().y();
    const qreal bottomDist = oldRect.bottom() - item->y() - item->height();

    qreal vMin = qMin(qMin(qAbs(topDist), qAbs(vCenterDist)), qAbs(bottomDist));

    if (qFuzzyCompare(vMin, qAbs(topDist))) {
        // Top alignment, do nothing
    } else if (qFuzzyCompare(vMin, qAbs(vCenterDist))) {
        item->setY(newRect.center().y() - item->height() / 2 + vCenterDist);
    } else if (qFuzzyCompare(vMin, qAbs(bottomDist))) {
        item->setY(newRect.bottom() - item->height() - bottomDist);
    }
}

void GridLayoutManager::layoutGeometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    Q_UNUSED(newGeometry);
    Q_UNUSED(oldGeometry);

    m_grid.clear();
    m_pointsForItem.clear();
    for (auto *item : layout()->childItems()) {
        // Stash the old config
        // m_parsedConfig[item->key()] = {item->x(), item->y(), item->width(), item->height(), item->rotation()};
        // Move the item to maintain the distance with the anchors point
        auto *itemCont = qobject_cast<ItemContainer *>(item);
        if (itemCont && itemCont != layout()->placeHolder()) {
            // NOTE: do not use positionItemAndAssign here, because we do not want to Q_EMIT layoutNeedsSaving, to not save after resize
            assignSpaceImpl(itemCont, positionItem(itemCont));
        }
    }
}

void GridLayoutManager::resetLayout()
{
    m_grid.clear();
    m_pointsForItem.clear();
    for (auto *item : layout()->childItems()) {
        auto *itemCont = qobject_cast<ItemContainer *>(item);
        if (itemCont && itemCont != layout()->placeHolder()) {
            // NOTE: do not use positionItemAndAssign here, because we do not want to Q_EMIT layoutNeedsSaving, to not save after resize
            assignSpaceImpl(itemCont, positionItem(itemCont));
        }
    }
}

void GridLayoutManager::resetLayoutFromConfig(const QRectF &newGeom, const QRectF &oldGeom)
{
    m_grid.clear();
    m_pointsForItem.clear();
    QList<ItemContainer *> missingItems;

    for (auto *item : layout()->childItems()) {
        auto *itemCont = qobject_cast<ItemContainer *>(item);
        if (itemCont && itemCont != layout()->placeHolder()) {
            if (!restoreItem(itemCont)) {
                missingItems << itemCont;
            }
        }
    }

    for (auto *item : std::as_const(missingItems)) {
        // NOTE: do not use positionItemAndAssign here, because we do not want to Q_EMIT layoutNeedsSaving, to not save after resize
        maintainItemEdgeAlignment(item, newGeom, oldGeom);
        assignSpaceImpl(item, positionItem(item));
    }

    if (!missingItems.isEmpty()) {
        layout()->save();
    }
}

bool GridLayoutManager::restoreItem(ItemContainer *item)
{
    auto it = m_parsedConfig.find(item->key());

    if (it != m_parsedConfig.end()) {
        // Actual restore
        item->setPosition(QPointF(it.value().x, it.value().y));
        item->setSize(QSizeF(it.value().width, it.value().height));
        item->setRotation(it.value().rotation);
        m_restoredItemKeys.insert(item->key());

        // NOTE: do not use positionItemAndAssign here, because we do not want to Q_EMIT layoutNeedsSaving, to not save after resize
        // If size is empty the layout is not in a valid state and probably startup is not completed yet
        if (!layout()->size().isEmpty()) {
            releaseSpaceImpl(item);
            assignSpaceImpl(item, positionItem(item));
        }

        return true;
    }

    return false;
}

bool GridLayoutManager::isRectAvailable(const QRectF &rect)
{
    // TODO: define directions in which it can grow
    if (rect.x() < 0 || rect.y() < 0 || rect.x() + rect.width() > layout()->width() || rect.y() + rect.height() > layout()->height()) {
        return false;
    }

    const QRect cellItemGeom = cellBasedGeometry(rect);

    for (int row = cellItemGeom.top(); row <= cellItemGeom.bottom(); ++row) {
        for (int column = cellItemGeom.left(); column <= cellItemGeom.right(); ++column) {
            if (!isCellAvailable(std::pair<int, int>(row, column))) {
                return false;
            }
        }
    }
    return true;
}

bool GridLayoutManager::assignSpaceImpl(ItemContainer *item, QRectF geometry)
{
    // Don't Q_EMIT extra layoutneedssaving signals
    releaseSpaceImpl(item);
    if (!isRectAvailable(geometry)) {
        qCDebug(CONTAINMENTLAYOUTMANAGER_DEBUG) << "Trying to take space not available" << item;
        return false;
    }

    const QRect cellItemGeom = cellBasedGeometry(geometry);

    for (int row = cellItemGeom.top(); row <= cellItemGeom.bottom(); ++row) {
        for (int column = cellItemGeom.left(); column <= cellItemGeom.right(); ++column) {
            std::pair<int, int> cell(row, column);
            m_grid.insert(cell, item);
            m_pointsForItem[item].insert(cell);
        }
    }

    // Reorder items tab order
    for (auto *i2 : layout()->childItems()) {
        auto *item2 = qobject_cast<ItemContainer *>(i2);
        if (item2 && item2->parentItem() == item->parentItem() && item != item2 && item2 != layout()->placeHolder() && item->y() < item2->y() + item2->height()
            && item->x() <= item2->x()) {
            item->stackBefore(item2);
            break;
        }
    }

    if (item->layoutAttached()) {
        connect(item, &ItemContainer::sizeHintsChanged, this, [this, item]() {
            adjustToItemSizeHints(item);
        });
    }

    return true;
}

void GridLayoutManager::releaseSpaceImpl(ItemContainer *item)
{
    auto it = m_pointsForItem.constFind(item);

    if (it == m_pointsForItem.cend()) {
        return;
    }

    for (const auto &point : it.value()) {
        m_grid.remove(point);
    }

    m_pointsForItem.erase(it);

    disconnect(item, &ItemContainer::sizeHintsChanged, this, nullptr);
}

int GridLayoutManager::rows() const
{
    return layout()->height() / cellSize().height();
}

int GridLayoutManager::columns() const
{
    return layout()->width() / cellSize().width();
}

void GridLayoutManager::adjustToItemSizeHints(ItemContainer *item)
{
    if (!item->layoutAttached() || item->editMode()) {
        return;
    }

    bool changed = false;

    // Minimum
    const qreal newMinimumHeight = item->layoutAttached()->property("minimumHeight").toReal();
    const qreal newMinimumWidth = item->layoutAttached()->property("minimumWidth").toReal();

    if (newMinimumHeight > item->height()) {
        item->setHeight(newMinimumHeight);
        changed = true;
    }
    if (newMinimumWidth > item->width()) {
        item->setWidth(newMinimumWidth);
        changed = true;
    }

    // Preferred: only for items which do not have a saved geometry, otherwise the
    // applet's preferred size would override the size chosen by the user on every startup
    if (!m_restoredItemKeys.contains(item->key())) {
        const qreal newPreferredHeight = item->layoutAttached()->property("preferredHeight").toReal();
        const qreal newPreferredWidth = item->layoutAttached()->property("preferredWidth").toReal();

        if (newPreferredHeight > item->height()) {
            item->setHeight(layout()->cellHeight() * ceil(newPreferredHeight / layout()->cellHeight()));
            changed = true;
        }
        if (newPreferredWidth > item->width()) {
            item->setWidth(layout()->cellWidth() * ceil(newPreferredWidth / layout()->cellWidth()));
            changed = true;
        }
    }

    /*// Maximum : IGNORE?
    const qreal newMaximumHeight = item->layoutAttached()->property("preferredHeight").toReal();
    const qreal newMaximumWidth = item->layoutAttached()->property("preferredWidth").toReal();

    if (newMaximumHeight > 0 && newMaximumHeight < height()) {
        item->setHeight(newMaximumHeight);
        changed = true;
    }
    if (newMaximumHeight > 0 && newMaximumWidth < width()) {
        item->setWidth(newMaximumWidth);
        changed = true;
    }*/

    // Relayout if anything changed
    if (changed && itemIsManaged(item)) {
        releaseSpace(item);
        assignSpace(item, positionItem(item));
    }
}

QRect GridLayoutManager::cellBasedGeometry(const QRectF &geom) const
{
    return QRect(round(qBound(0.0, geom.x(), qMax(0.0, layout()->width() - geom.width())) / cellSize().width()),
                 round(qBound(0.0, geom.y(), qMax(0.0, layout()->height() - geom.height())) / cellSize().height()),
                 round((qreal)geom.width() / cellSize().width()),
                 round((qreal)geom.height() / cellSize().height()));
}

QRect GridLayoutManager::cellBasedBoundingGeometry(const QRectF &geom) const
{
    return QRect(floor(qBound(0.0, geom.x(), layout()->width() - geom.width()) / cellSize().width()),
                 floor(qBound(0.0, geom.y(), layout()->height() - geom.height()) / cellSize().height()),
                 ceil((qreal)geom.width() / cellSize().width()),
                 ceil((qreal)geom.height() / cellSize().height()));
}

bool GridLayoutManager::isOutOfBounds(const std::pair<int, int> &cell) const
{
    return cell.first < 0 || cell.second < 0 || cell.first >= rows() || cell.second >= columns();
}

bool GridLayoutManager::isCellAvailable(const std::pair<int, int> &cell) const
{
    return !isOutOfBounds(cell) && !m_grid.contains(cell);
}

QRectF GridLayoutManager::itemGeometry(QQuickItem *item) const
{
    return {item->property("x").toReal(), item->property("y").toReal(), item->width(), item->height()};
}

std::pair<int, int>
GridLayoutManager::nextCell(const std::pair<int, int> &cell, AppletsLayout::PreferredLayoutDirection direction, AppletsLayout::WrapDirection wrap) const
{
    std::pair<int, int> nCell = cell;

    const int wrapStep = wrap == AppletsLayout::WrapBackward ? -1 : 1;

    switch (direction) {
    case AppletsLayout::AppletsLayout::BottomToTop:
        if (--nCell.first < 0) {
            nCell.first = rows() - 1;
            nCell.second += wrapStep;
        }
        break;
    case AppletsLayout::AppletsLayout::TopToBottom:
        if (++nCell.first >= rows()) {
            nCell.first = 0;
            nCell.second += wrapStep;
        }
        break;
    case AppletsLayout::AppletsLayout::RightToLeft:
        if (--nCell.second < 0) {
            nCell.second = columns() - 1;
            nCell.first += wrapStep;
        }
        break;
    case AppletsLayout::AppletsLayout::LeftToRight:
    default:
        if (++nCell.second >= columns()) {
            nCell.second = 0;
            nCell.first += wrapStep;
        }
        break;
    }

    return nCell;
}

std::pair<int, int> GridLayoutManager::nextAvailableCell(const std::pair<int, int> &cell,
                                                         AppletsLayout::PreferredLayoutDirection direction,
                                                         AppletsLayout::WrapDirection wrap) const
{
    // Let's start from the nearest cell in the grid
    std::pair<int, int> nCell = {std::min(cell.first, rows() - 1), std::min(cell.second, columns() - 1)};
    const int wrapStep = wrap == AppletsLayout::WrapBackward ? -1 : 1;

    while (!isOutOfBounds(nCell)) {
        nCell = nextCell(nCell, direction, wrap);

        if (isOutOfBounds(nCell)) {
            switch (direction) {
            case AppletsLayout::AppletsLayout::BottomToTop:
            case AppletsLayout::AppletsLayout::TopToBottom:
                nCell.second += wrapStep;
                break;
            case AppletsLayout::AppletsLayout::RightToLeft:
            case AppletsLayout::AppletsLayout::LeftToRight:
            default:
                nCell.first += wrapStep;
                break;
            }
        }

        if (isCellAvailable(nCell)) {
            return nCell;
        }
    }

    return std::pair<int, int>(-1, -1);
}

std::pair<int, int>
GridLayoutManager::nextTakenCell(const std::pair<int, int> &cell, AppletsLayout::PreferredLayoutDirection direction, AppletsLayout::WrapDirection wrap) const
{
    std::pair<int, int> nCell = {std::min(cell.first, rows() - 1), std::min(cell.second, columns() - 1)};
    while (!isOutOfBounds(nCell)) {
        nCell = nextCell(nCell, direction, wrap);

        if (isOutOfBounds(nCell)) {
            switch (direction) {
            case AppletsLayout::AppletsLayout::BottomToTop:
                --nCell.second;
                break;
            case AppletsLayout::AppletsLayout::TopToBottom:
                ++nCell.second;
                break;
            case AppletsLayout::AppletsLayout::RightToLeft:
                --nCell.first;
                break;
            case AppletsLayout::AppletsLayout::LeftToRight:
            default:
                ++nCell.first;
                break;
            }
        }

        if (!isCellAvailable(nCell)) {
            return nCell;
        }
    }

    return std::pair<int, int>(-1, -1);
}

int GridLayoutManager::freeSpaceInDirection(const std::pair<int, int> &cell,
                                            AppletsLayout::PreferredLayoutDirection direction,
                                            AppletsLayout::WrapDirection wrap,
                                            int maxCellsNeeded) const
{
    std::pair<int, int> nCell = cell;

    int avail = 0;

    while (isCellAvailable(nCell)) {
        if (avail >= maxCellsNeeded) {
            break;
        }
        ++avail;
        nCell = nextCell(nCell, direction, wrap);
    }

    return avail;
}

QRectF GridLayoutManager::nextAvailableSpace(ItemContainer *item,
                                             const QSizeF &minimumSize,
                                             AppletsLayout::PreferredLayoutDirection direction,
                                             AppletsLayout::WrapDirection wrap) const
{
    // The mionimum size in grid units
    const QSize minimumGridSize(ceil((qreal)minimumSize.width() / cellSize().width()), ceil((qreal)minimumSize.height() / cellSize().height()));

    QRect itemCellGeom = cellBasedGeometry(itemGeometry(item));
    itemCellGeom.setWidth(qMax(itemCellGeom.width(), minimumGridSize.width()));
    itemCellGeom.setHeight(qMax(itemCellGeom.height(), minimumGridSize.height()));

    QSize partialSize;

    std::pair<int, int> cell(itemCellGeom.y(), itemCellGeom.x());
    if (direction == AppletsLayout::AppletsLayout::RightToLeft) {
        cell.second += itemCellGeom.width();
    } else if (direction == AppletsLayout::AppletsLayout::BottomToTop) {
        cell.first += itemCellGeom.height();
    }

    if (!isCellAvailable(cell)) {
        cell = nextAvailableCell(cell, direction, wrap);
    }

    while (!isOutOfBounds(cell) && isCellAvailable(cell)) {
        if (direction == AppletsLayout::LeftToRight || direction == AppletsLayout::RightToLeft) {
            partialSize = QSize(INT_MAX, 0);

            int currentRow = cell.first;
            for (; currentRow < cell.first + itemCellGeom.height(); ++currentRow) {
                const int freeRow = freeSpaceInDirection(std::pair<int, int>(currentRow, cell.second), direction, wrap, itemCellGeom.width());

                partialSize.setWidth(qMin(partialSize.width(), freeRow));

                if (freeRow > 0) {
                    partialSize.setHeight(partialSize.height() + 1);
                } else if (partialSize.height() < minimumGridSize.height()) {
                    break;
                }

                if (partialSize.width() >= itemCellGeom.width() && partialSize.height() >= itemCellGeom.height()) {
                    break;
                } else if (partialSize.width() < minimumGridSize.width()) {
                    break;
                }
            }
        } else if (direction == AppletsLayout::TopToBottom || direction == AppletsLayout::BottomToTop) {
            partialSize = QSize(0, INT_MAX);

            int currentColumn = cell.second;
            for (; currentColumn < cell.second + itemCellGeom.width(); ++currentColumn) {
                const int freeColumn = freeSpaceInDirection(std::pair<int, int>(cell.first, currentColumn), direction, wrap, itemCellGeom.height());

                partialSize.setHeight(qMin(partialSize.height(), freeColumn));

                if (freeColumn > 0) {
                    partialSize.setWidth(partialSize.width() + 1);
                } else if (partialSize.width() < minimumGridSize.width()) {
                    break;
                }

                if (partialSize.width() >= itemCellGeom.width() && partialSize.height() >= itemCellGeom.height()) {
                    break;
                } else if (partialSize.height() < minimumGridSize.height()) {
                    break;
                }
            }
        }
        if (isOutOfBounds(cell)) {
            return QRectF();
        }
        if (partialSize.width() >= minimumGridSize.width() && partialSize.height() >= minimumGridSize.height()) {
            const int width = qMin(itemCellGeom.width(), partialSize.width()) * cellSize().width();
            const int height = qMin(itemCellGeom.height(), partialSize.height()) * cellSize().height();
            switch (direction) {
            case AppletsLayout::AppletsLayout::BottomToTop:
                return QRectF(cell.second * cellSize().width(), (cell.first + 1) * cellSize().height() - height, width, height);
                break;
            case AppletsLayout::AppletsLayout::TopToBottom:
                return QRectF(cell.second * cellSize().width(), cell.first * cellSize().height(), width, height);
                break;
            case AppletsLayout::AppletsLayout::RightToLeft:
                return QRectF((cell.second + 1) * cellSize().width() - width, cell.first * cellSize().height(), width, height);
                break;
            case AppletsLayout::AppletsLayout::LeftToRight:
            default:
                return QRectF(cell.second * cellSize().width(), cell.first * cellSize().height(), width, height);
                break;
            }
        } else {
            cell = nextAvailableCell(cell, direction, wrap);
        }
    }

    // We didn't manage to find layout space, return invalid geometry
    return {};
}

#include "moc_gridlayoutmanager.cpp"
