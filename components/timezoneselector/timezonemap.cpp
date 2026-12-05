// SPDX-FileCopyrightText: 2026 Peder Bergan <contact@pederbe.dev>
// SPDX-License-Identifier: GPL-2.0-or-later

#include "timezonemap.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QTimeZone>

using namespace Qt::StringLiterals;

namespace
{
constexpr int LandFlag = 0x80;
constexpr int RegionMask = LandFlag - 1;

struct ZoneLocation {
    QString id;
    QPointF position;
    int region;
};

struct MapData {
    const QImage world{u":/plasma-workspace/timezone/world.png"_s};
    const QImage zones{u":/plasma-workspace/timezone/zones.png"_s};
    QList<int> regionBands;
    QList<ZoneLocation> locations;

    MapData()
    {
        QFile file(u":/plasma-workspace/timezone/locations.json"_s);
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonObject data = QJsonDocument::fromJson(file.readAll()).object();
            for (const auto band : data.value(u"bands"_s).toArray()) {
                regionBands.append(band.toInt());
            }
            const QJsonObject positions = data.value(u"locations"_s).toObject();
            const auto available = QTimeZone::availableTimeZoneIds();
            for (auto [key, value] : positions.asKeyValueRange()) {
                const QString id = key.toString();
                if (!available.contains(id.toUtf8())) {
                    continue;
                }
                const QJsonArray location = value.toArray();
                locations.append(ZoneLocation{id, QPointF(location.at(0).toDouble(), location.at(1).toDouble()), location.at(2).toInt()});
            }
        }
    }

    int bandFor(int index) const
    {
        return regionBands.value(index & RegionMask);
    }

    bool matchesSelectionArea(int region, int index) const
    {
        return index & LandFlag ? region == (index & RegionMask) : bandFor(region) == bandFor(index);
    }

    const ZoneLocation *find(const QString &id) const
    {
        const auto it = std::ranges::find(locations, id, &ZoneLocation::id);
        return it == locations.end() ? nullptr : &*it;
    }
};

const MapData &mapData()
{
    static const MapData data;
    return data;
}
}

TimeZoneMap::TimeZoneMap(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    const QSize size = mapData().world.size();
    setImplicitSize(size.width(), size.height());
    setOpaquePainting(true);
    setMipmap(true);
    connect(this, &TimeZoneMap::selectedTimeZoneChanged, this, &TimeZoneMap::updateHighlight);
    connect(this, &TimeZoneMap::hoveredPositionChanged, this, [this] {
        const int band = mapData().bandFor(indexAt(m_hoveredPosition));
        if (band != m_hoveredBand) {
            m_hoveredBand = band;
            updateHighlight();
        }
    });
    connect(this, &TimeZoneMap::hoverColorChanged, this, &TimeZoneMap::updateHighlight);
}

bool TimeZoneMap::hasSelectedRegion() const
{
    return mapData().find(m_selectedTimeZone) != nullptr;
}

QPointF TimeZoneMap::selectedPosition() const
{
    const ZoneLocation *city = mapData().find(m_selectedTimeZone);
    return city ? city->position : QPointF(-1, -1);
}

bool TimeZoneMap::shouldKeepSelectedTimeZoneAt(const QPointF &position) const
{
    const auto &data = mapData();
    const ZoneLocation *city = data.find(m_selectedTimeZone);
    if (!city || city->position.x() < 0) {
        return false;
    }

    // Keep the existing pin behavior when the raster disagrees with its band
    // or this city is the nearest one in the clicked display band.
    return data.bandFor(indexAt(city->position)) != data.bandFor(city->region) || nearestTimeZone(position, indexAt(position) & RegionMask) == city->id;
}

int TimeZoneMap::indexAt(const QPointF &position) const
{
    const QImage &zones = mapData().zones;
    if (zones.isNull() || !QRectF(0, 0, 1, 1).contains(position)) {
        return 0;
    }

    const int x = std::min(int(position.x() * zones.width()), zones.width() - 1);
    const int y = std::min(int(position.y() * zones.height()), zones.height() - 1);
    return zones.pixelIndex(x, y);
}

QString TimeZoneMap::timeZoneAt(const QPointF &position) const
{
    return nearestTimeZone(position, indexAt(position));
}

QString TimeZoneMap::nearestTimeZone(const QPointF &position, int index) const
{
    if ((index & RegionMask) == 0) {
        return {};
    }

    const auto &data = mapData();
    const QSize size = data.world.size();
    const ZoneLocation *nearest = nullptr;
    qreal bestDistance = std::numeric_limits<qreal>::max();

    // Measure distance in map pixels so the normalized axes respect the aspect ratio.
    for (const ZoneLocation &city : data.locations) {
        if (city.position.x() < 0 || !data.matchesSelectionArea(city.region, index)) {
            continue;
        }
        const qreal dx = std::abs(city.position.x() - position.x()) * size.width();
        const qreal dy = std::abs(city.position.y() - position.y()) * size.height();
        const qreal distance = dx + dy;
        if (distance < bestDistance) {
            bestDistance = distance;
            nearest = &city;
        }
    }
    return nearest ? nearest->id : QString();
}

void TimeZoneMap::updateHighlight()
{
    const auto &data = mapData();
    const ZoneLocation *city = data.find(m_selectedTimeZone);
    const int selectedBand = city ? data.bandFor(city->region) : 0;
    if (selectedBand || m_hoveredBand) {
        QList<QRgb> palette(256, qRgba(0, 0, 0, 0));
        QColor hoverColor = m_hoverColor;
        hoverColor.setAlphaF(hoverColor.alphaF() * 0.57);
        for (int region = 1; region < data.regionBands.size(); ++region) {
            const int band = data.bandFor(region);
            if (band == selectedBand) {
                palette[region] = qRgb(112, 146, 199);
                palette[region | LandFlag] = qRgb(140, 206, 85);
            } else if (band == m_hoveredBand) {
                palette[region] = hoverColor.rgba();
                palette[region | LandFlag] = hoverColor.rgba();
            }
        }

        m_highlight = data.zones;
        m_highlight.setColorTable(palette);
    } else {
        m_highlight = {};
    }
    update();
}

void TimeZoneMap::paint(QPainter *painter)
{
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(boundingRect(), mapData().world);
    if (!m_highlight.isNull()) {
        painter->drawImage(boundingRect(), m_highlight);
    }
}

#include "moc_timezonemap.cpp"
