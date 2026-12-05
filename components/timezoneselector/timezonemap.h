// SPDX-FileCopyrightText: 2026 Peder Bergan <contact@pederbe.dev>
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QColor>
#include <QImage>
#include <QQuickPaintedItem>
#include <qqmlregistration.h>

class TimeZoneMap : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString selectedTimeZone MEMBER m_selectedTimeZone NOTIFY selectedTimeZoneChanged)
    Q_PROPERTY(QPointF hoveredPosition MEMBER m_hoveredPosition NOTIFY hoveredPositionChanged)
    Q_PROPERTY(QColor hoverColor MEMBER m_hoverColor NOTIFY hoverColorChanged)
    Q_PROPERTY(bool hasSelectedRegion READ hasSelectedRegion NOTIFY selectedTimeZoneChanged)
    Q_PROPERTY(QPointF selectedPosition READ selectedPosition NOTIFY selectedTimeZoneChanged)

public:
    explicit TimeZoneMap(QQuickItem *parent = nullptr);

    bool hasSelectedRegion() const;
    QPointF selectedPosition() const;
    Q_INVOKABLE bool shouldKeepSelectedTimeZoneAt(const QPointF &position) const;
    Q_INVOKABLE QString timeZoneAt(const QPointF &position) const;
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void selectedTimeZoneChanged();
    void hoveredPositionChanged();
    void hoverColorChanged();

private:
    int indexAt(const QPointF &position) const;
    QString nearestTimeZone(const QPointF &position, int index) const;
    void updateHighlight();

    QString m_selectedTimeZone;
    QPointF m_hoveredPosition{-1, -1};
    int m_hoveredBand = 0;
    QColor m_hoverColor = Qt::transparent;
    QImage m_highlight;
};
