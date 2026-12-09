"""Independent reference values for the GeoMgrs tests.

Written from textbook formulas, without GeographicLib, so the C++ tests compare two
separate implementations:

* UTM forward: Snyder, "Map Projections - A Working Manual" (USGS PP 1395), eq. 8-9, 8-10.
* MGRS letters: the AA (MGRS-New) scheme used with WGS84.
* Local frame: exact geodetic <-> ECEF <-> ENU, with Unreal axes X=east, Y=south, Z=up (cm).

Run:  python -I Tools/mgrs_reference.py  > Source/GeoMgrs/Private/Tests/GeoMgrsVectors.inl

Nothing is imported from the other Tools scripts on purpose: the constants below are this implementation's own.
"""

import math
import random

A = 6378137.0
F = 1 / 298.257223563
E2 = F * (2 - F)
EP2 = E2 / (1 - E2)
K0 = 0.9996
FALSE_EASTING = 500000.0
FALSE_NORTHING_SOUTH = 10000000.0
ZONE_WIDTH_DEG = 6
BAND_HEIGHT_DEG = 8
SQUARE_M = 100000              # the 100 km square a letter pair names
ROW_OFFSET_EVEN_ZONE = 5
CM_PER_M = 100.0
ECEF_TO_GEODETIC_ITERATIONS = 20

BANDS = "CDEFGHJKLMNPQRSTUVWXX"
COLUMN_SETS = ["STUVWXYZ", "ABCDEFGH", "JKLMNPQR"]  # zone % 3 == 0, 1, 2
ROWS = "ABCDEFGHJKLMNPQRSTUV"

# ---------------------------------------------------------------- the test vectors

NAMED_POINTS = [
    ("Seoul City Hall", 37.5665, 126.9780),
    ("Baengnyeong-do", 37.9667, 124.6500),
    ("Dokdo", 37.2417, 131.8667),
    ("Marado", 33.1167, 126.2667),
    ("Busan", 35.1796, 129.0756),
    ("West of 126E", 36.5, 125.9999),
    ("East of 126E", 36.5, 126.0001),
]
RANDOM_SEED = 20261201
RANDOM_POINTS = 40
RANDOM_LAT_RANGE = (33.0, 38.6)
RANDOM_LON_RANGE = (124.6, 131.9)
EDGE_MARGIN_M = 0.05   # the 1 m digits are only compared when the point is not this close to a square edge

FRAME_ORIGIN = (37.5665, 126.9780, 0.0)   # lat, lon, h
FRAME_POINTS_CM = [(0, 0, 0), (500000, 0, 0), (0, -500000, 0), (-500000, 500000, 0), (350000, 350000, 25000),
                   (0, 0, 120000), (-499999.5, -499999.5, -3000)]


def meridian_arc(phi):
    e4, e6 = E2 * E2, E2 * E2 * E2
    return A * ((1 - E2 / 4 - 3 * e4 / 64 - 5 * e6 / 256) * phi
                - (3 * E2 / 8 + 3 * e4 / 32 + 45 * e6 / 1024) * math.sin(2 * phi)
                + (15 * e4 / 256 + 45 * e6 / 1024) * math.sin(4 * phi)
                - (35 * e6 / 3072) * math.sin(6 * phi))


def standard_zone(lat, lon):
    # Korea has no special zones (the exceptions are 32V and 31X-37X).
    return int(math.floor((lon + 180) / ZONE_WIDTH_DEG)) % 60 + 1


def utm_forward(lat, lon):
    zone = standard_zone(lat, lon)
    lon0 = math.radians((zone - 1) * ZONE_WIDTH_DEG - 180 + ZONE_WIDTH_DEG // 2)
    phi, lam = math.radians(lat), math.radians(lon)
    n = A / math.sqrt(1 - E2 * math.sin(phi) ** 2)
    t = math.tan(phi) ** 2
    c = EP2 * math.cos(phi) ** 2
    a = (lam - lon0) * math.cos(phi)
    m = meridian_arc(phi)
    x = K0 * n * (a + (1 - t + c) * a ** 3 / 6
                  + (5 - 18 * t + t * t + 72 * c - 58 * EP2) * a ** 5 / 120) + FALSE_EASTING
    y = K0 * (m + n * math.tan(phi) * (a * a / 2 + (5 - t + 9 * c + 4 * c * c) * a ** 4 / 24
                                       + (61 - 58 * t + t * t + 600 * c - 330 * EP2) * a ** 6 / 720))
    if lat < 0:
        y += FALSE_NORTHING_SOUTH
    return zone, x, y


def mgrs(lat, lon, zone, e, n):
    band = BANDS[int(math.floor(lat / BAND_HEIGHT_DEG + 10))]
    col = COLUMN_SETS[zone % len(COLUMN_SETS)][int(math.floor(e / SQUARE_M)) - 1]
    row = ROWS[(int(math.floor(n / SQUARE_M)) + (ROW_OFFSET_EVEN_ZONE if zone % 2 == 0 else 0)) % len(ROWS)]
    return "%02d%s%s%s%05d%05d" % (zone, band, col, row, int(math.floor(e)) % SQUARE_M, int(math.floor(n)) % SQUARE_M)


def geodetic_to_ecef(lat, lon, h):
    phi, lam = math.radians(lat), math.radians(lon)
    n = A / math.sqrt(1 - E2 * math.sin(phi) ** 2)
    return ((n + h) * math.cos(phi) * math.cos(lam),
            (n + h) * math.cos(phi) * math.sin(lam),
            (n * (1 - E2) + h) * math.sin(phi))


def ecef_to_geodetic(x, y, z):
    lon = math.atan2(y, x)
    p = math.hypot(x, y)
    phi = math.atan2(z, p * (1 - E2))
    for _ in range(ECEF_TO_GEODETIC_ITERATIONS):
        n = A / math.sqrt(1 - E2 * math.sin(phi) ** 2)
        h = p / math.cos(phi) - n
        phi = math.atan2(z, p * (1 - E2 * n / (n + h)))
    n = A / math.sqrt(1 - E2 * math.sin(phi) ** 2)
    h = p / math.cos(phi) - n
    return math.degrees(phi), math.degrees(lon), h


def unreal_to_geodetic(origin, ue):
    lat0, lon0, h0 = origin
    x0, y0, z0 = geodetic_to_ecef(lat0, lon0, h0)
    phi, lam = math.radians(lat0), math.radians(lon0)
    east, north, up = ue[0] / CM_PER_M, -ue[1] / CM_PER_M, ue[2] / CM_PER_M
    dx = -math.sin(lam) * east - math.sin(phi) * math.cos(lam) * north + math.cos(phi) * math.cos(lam) * up
    dy = math.cos(lam) * east - math.sin(phi) * math.sin(lam) * north + math.cos(phi) * math.sin(lam) * up
    dz = math.cos(phi) * north + math.sin(phi) * up
    return ecef_to_geodetic(x0 + dx, y0 + dy, z0 + dz)


def test_points():
    """The named points, then the random ones (a fixed seed, so the file is the same on every run)."""
    rng = random.Random(RANDOM_SEED)
    return NAMED_POINTS + [("random %d" % i, rng.uniform(*RANDOM_LAT_RANGE), rng.uniform(*RANDOM_LON_RANGE))
                           for i in range(RANDOM_POINTS)]


def mgrs_vectors(points):
    """(name, lat, lon, zone, easting, northing, MGRS text, safe) per point."""
    rows = []
    for name, lat, lon in points:
        zone, e, n = utm_forward(lat, lon)
        safe = EDGE_MARGIN_M < (e % 1.0) < 1 - EDGE_MARGIN_M and EDGE_MARGIN_M < (n % 1.0) < 1 - EDGE_MARGIN_M
        rows.append((name, lat, lon, zone, e, n, mgrs(lat, lon, zone, e, n), safe))
    return rows


def frame_vectors(origin, ue_points):
    """(ue x, y, z in cm, lon, lat, h) per point."""
    rows = []
    for ue in ue_points:
        lat, lon, h = unreal_to_geodetic(origin, ue)
        rows.append((ue[0], ue[1], ue[2], lon, lat, h))
    return rows


def render(mgrs_rows, origin, frame_rows):
    """The lines of GeoMgrsVectors.inl."""
    lines = ["// Generated by Tools/mgrs_reference.py (independent of GeographicLib). Do not edit.",
             "// { name, lat, lon, zone, easting, northing, mgrs10, mgrs_safe }",
             "static const FGeoMgrsVector GMgrsVectors[] = {"]
    for name, lat, lon, zone, e, n, text, safe in mgrs_rows:
        lines.append('	{ TEXT("%s"), %.9f, %.9f, %d, %.4f, %.4f, TEXT("%s"), %s },'
                     % (name, lat, lon, zone, e, n, text, "true" if safe else "false"))
    lines.append("};")
    lines.append("// { ue_x, ue_y, ue_z (cm), lon, lat, h (m) } for origin %.4f, %.4f, %.1f" % origin)
    lines.append("static const FGeoFrameVector GFrameVectors[] = {")
    for row in frame_rows:
        lines.append("	{ %.3f, %.3f, %.3f, %.12f, %.12f, %.6f }," % row)
    lines.append("};")
    return lines


def main():
    for line in render(mgrs_vectors(test_points()), FRAME_ORIGIN, frame_vectors(FRAME_ORIGIN, FRAME_POINTS_CM)):
        print(line)


if __name__ == "__main__":
    main()
