#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Peder Bergan <contact@pederbe.dev>
# SPDX-License-Identifier: GPL-2.0-or-later

"""Generate the static time zone map and its lookup data. See README."""

import argparse
import json
import re
from datetime import datetime, timedelta
from pathlib import Path
from zipfile import ZipFile
from zoneinfo import ZoneInfo

import ijson
import numpy as np
from PIL import Image, ImageChops
from rasterio.features import rasterize
from rasterio.transform import from_bounds

SIZE = (2048, 888)
LAND = 0x80

# The original artwork uses a Miller cylindrical projection. Keep its
# wide polar crop and shift the seam by 12 degrees.
SOUTH, NORTH = -59, 85
WEST_SHIFT = round(12 / 360 * SIZE[0])
SOURCE_SHAPE = ((NORTH - SOUTH) * 10, SIZE[0])
TRANSFORM = from_bounds(-180, SOUTH, 180, NORTH, SIZE[0], SOURCE_SHAPE[0])


def miller_y(latitude):
    return 1.25 * np.log(np.tan(np.pi / 4 + 0.4 * np.deg2rad(latitude)))


TOP = miller_y(NORTH)
SPAN = TOP - miller_y(SOUTH)


def project(longitude, latitude):
    if latitude < SOUTH or latitude > NORTH:
        return -1, -1
    x = ((longitude + 180) / 360 - WEST_SHIFT / SIZE[0]) % 1
    return x, (TOP - miller_y(latitude)) / SPAN


def project_image(image):
    centres = (np.arange(SIZE[1]) + 0.5) / SIZE[1]
    projected_y = TOP - centres * SPAN
    latitudes = np.rad2deg((np.arctan(np.exp(projected_y / 1.25)) - np.pi / 4) / 0.4)
    rows = ((NORTH - latitudes) * 10).astype(int)
    return Image.fromarray(np.roll(image[rows], -WEST_SHIFT, axis=1))


def base_offset(zoneinfo, tzid, year):
    with (zoneinfo / tzid).open("rb") as source:
        zone = ZoneInfo.from_file(source)
    start = datetime(year, 1, 1, 12, tzinfo=zone)
    days = (datetime(year + 1, 1, 1) - datetime(year, 1, 1)).days
    # A static band shows the lower UTC offset wherever clocks change
    # seasonally. This also handles zones whose DST adjustment is negative.
    offset = min((start + timedelta(days=day)).utcoffset() for day in range(days))
    return int(offset.total_seconds())


def draw_regions(zip_path, zoneinfo, year, land):
    land_pixels = np.asarray(land, dtype=bool)
    image = np.zeros(land_pixels.shape, dtype=np.uint8)
    regions = {}
    bands = [0]
    bands_by_offset = {}
    overlaps = {}
    with ZipFile(zip_path) as archive:
        with archive.open("combined-with-oceans-now.json") as source:
            for feature in ijson.items(source, "features.item", use_float=True):
                tzid = feature["properties"]["tzid"]
                region = len(bands)
                if region >= LAND or tzid in regions:
                    raise ValueError(f"Cannot assign a raster index to {tzid}")
                offset = base_offset(zoneinfo, tzid, year)
                bands.append(bands_by_offset.setdefault(offset, len(bands_by_offset) + 1))
                regions[tzid] = region
                # Rasterize the area at each pixel centre.
                mask = rasterize(
                    [(feature["geometry"], 1)], out_shape=SOURCE_SHAPE, transform=TRANSFORM, dtype="uint8", skip_invalid=False
                )
                coverage = np.asarray(project_image(mask), dtype=bool)
                for y, x in np.argwhere(coverage & land_pixels & (image != 0)):
                    overlaps.setdefault((int(x), int(y)), {int(image[y, x])}).add(region)
                image[coverage] = region
    return Image.fromarray(image), regions, bands, overlaps


def draw_land(path):
    features = json.loads(path.read_text())["features"]
    image = rasterize(
        [(feature["geometry"], 255) for feature in features],
        out_shape=SOURCE_SHAPE,
        transform=TRANSFORM,
        dtype="uint8",
        skip_invalid=False,
    )
    return project_image(image)


def draw_world(zones, land):
    # Mark boundaries between base offsets on land and at sea.
    horizontal = ImageChops.difference(zones, ImageChops.offset(zones, 1, 0))
    vertical = ImageChops.difference(zones, ImageChops.offset(zones, 0, 1))
    vertical.paste(0, (0, 0, zones.width, 1))
    edges = ImageChops.lighter(horizontal, vertical).point(lambda value: 255 if value else 0)

    image = Image.new("RGB", SIZE, "#95a9c8")
    image.paste("#f0ebeb", mask=land)
    borders = Image.composite(Image.new("RGB", SIZE, "#607692"), image, edges)
    return Image.blend(image, borders, 0.52)


def decode_angle(value, degree_digits):
    degrees = int(value[1 : 1 + degree_digits])
    minutes = int(value[1 + degree_digits : 3 + degree_digits])
    seconds = int(value[3 + degree_digits :] or 0)
    sign = -1 if value[0] == "-" else 1
    return sign * (degrees + minutes / 60 + seconds / 3600)


def city_positions(path, region_by_city):
    positions = {}
    for line in path.read_text().splitlines():
        line = line.partition("#")[0].strip()
        if not line:
            continue
        _, coordinates, tzid, *_ = line.split()
        latitude, longitude = re.fullmatch(r"([+-]\d{4}(?:\d{2})?)([+-]\d{5}(?:\d{2})?)", coordinates).groups()
        x, y = project(decode_angle(longitude, 3), decode_angle(latitude, 2))
        positions[tzid] = [round(x, 7), round(y, 7), region_by_city[tzid]]
    return positions


def resolve_land_regions(zones, land, bands, overlaps, positions):
    cities = {}
    city_pixels = {}
    for x, y, region in positions.values():
        if x < 0:
            continue
        x, y = x * zones.width, y * zones.height
        cities.setdefault(region, []).append((x, y))
        pixel = min(int(x), zones.width - 1), min(int(y), zones.height - 1)
        city_pixels.setdefault(pixel, set()).add(region)

    resolved = zones.copy()
    # Keep the displayed band where source regions overlap. Within that band,
    # use the nearest city in a region that covers the pixel.
    for (x, y), contenders in overlaps.items():
        original = zones.getpixel((x, y))
        matching = [region for region in contenders if bands[region] == bands[original]]
        if len(matching) > 1:
            distances = (
                (abs(x + 0.5 - cx) + abs(y + 0.5 - cy), region)
                for region in matching
                for cx, cy in cities.get(region, ())
            )
            _, region = min(distances, default=(float("inf"), original))
            resolved.putpixel((x, y), region)

    # A pixel centre can miss a nearby narrow region even when the city lies
    # inside it. Keep an unambiguous city pixel in its own region in that case.
    land_regions = ImageChops.multiply(zones, land)
    for (x, y), regions in city_pixels.items():
        if len(regions) != 1:
            continue
        (region,) = regions
        original = land_regions.getpixel((x, y))
        if original != region and bands[original] == bands[region]:
            neighbors = land_regions.crop((x - 1, y - 1, x + 2, y + 2)).getcolors()
            if any(value == region for _, value in neighbors):
                resolved.putpixel((x, y), region)
    return resolved


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("time_zones", type=Path, help="timezones-with-oceans-now.geojson.zip")
    parser.add_argument("names", type=Path, help="timezone-names-with-oceans-Now.json")
    parser.add_argument("cities", type=Path, help="IANA zone.tab from the same release")
    parser.add_argument("land", type=Path, help="Natural Earth ne_50m_land.geojson")
    parser.add_argument("zoneinfo", type=Path, help="directory built by zic from the matching IANA release")
    parser.add_argument("year", type=int, help="year used to determine each offset band")
    args = parser.parse_args()

    land = draw_land(args.land)
    zones, regions, bands, overlaps = draw_regions(args.time_zones, args.zoneinfo, args.year, land)
    region_by_city = {
        city: regions[tzid]
        for tzid, cities in json.loads(args.names.read_text()).items()
        for city in cities
    }
    positions = city_positions(args.cities, region_by_city)
    # The fixed-offset regions have no city to place on the map.
    for tzid, region in (regions | region_by_city).items():
        if tzid.startswith("Etc/"):
            positions[tzid] = [-1, -1, region]
    zones = resolve_land_regions(zones, land, bands, overlaps, positions)

    output = Path(__file__).parent
    band_image = zones.point(bands + [0] * (256 - len(bands)))
    draw_world(band_image, land).save(output / "world.png", optimize=True)

    # Low seven bits are the timekeeping region. The high bit marks physical land.
    # Keep a non-grayscale palette so PNG readers preserve the raw indexes.
    zones.paste(zones.point(lambda index: index | LAND), mask=land)
    zones.putpalette([component for index in range(256) for component in (index, 0, 0)])
    zones.save(output / "zones.png", optimize=True)

    rows = [json.dumps(tzid) + ":" + json.dumps(positions[tzid], separators=(",", ":")) for tzid in sorted(positions)]
    band_indexes = json.dumps(bands, separators=(",", ":"))
    (output / "locations.json").write_text(f'{{"bands":{band_indexes},\n"locations":{{\n' + ",\n".join(rows) + "\n}}\n")


if __name__ == "__main__":
    main()
