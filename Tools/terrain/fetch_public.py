"""Fetches public, login-free stand-in data for the play region into Saved/Terrain/src.

  Tools/.venv/Scripts/python.exe Tools/terrain/fetch_public.py

* Copernicus DEM GLO-30 (AWS Open Data, 1 arc-second, heights above EGM2008). A surface model:
  building and tree tops are included. Only the window around the region is read.
* EGM2008 geoid undulation grid from the PROJ CDN (us_nga_egm08_25.tif, 2.5 arc-minute).

The real inputs are the NGII DEM, orthophoto and KNGeoid24 (need a NGII platform login); pass them
to bake_terrain.py / make_tiles.py instead. Nothing here is uploaded anywhere.
"""

import argparse
import math
import os

import numpy as np
import rasterio
from rasterio.merge import merge
from rasterio.windows import from_bounds

import terrain_common as tc

COPERNICUS = "/vsicurl/https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_{ns}{lat:02d}_00_{ew}{lon:03d}_00_DEM/Copernicus_DSM_COG_10_{ns}{lat:02d}_00_{ew}{lon:03d}_00_DEM.tif"
EGM2008 = "/vsicurl/https://cdn.proj.org/us_nga_egm08_25.tif"

DEFAULT_MARGIN_M = 1000.0
GEOID_PAD_DEG = 0.25   # the geoid grid is coarse (2.5 arc-minutes): keep a few nodes around the region
GDAL_REMOTE_ENV = {"GDAL_DISABLE_READDIR_ON_OPEN": "EMPTY_DIR", "CPL_VSIL_CURL_ALLOWED_EXTENSIONS": ".tif"}

ATTRIBUTION = """Copernicus DEM GLO-30: produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and
(c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA;
all rights reserved. Source: https://registry.opendata.aws/copernicus-dem/
EGM2008 geoid grid: US National Geospatial-Intelligence Agency, via https://cdn.proj.org/ (us_nga_egm08_25.tif).
"""


def copernicus_tiles(west, south, east, north):
    for lat in range(math.floor(south), math.floor(north) + 1):
        for lon in range(math.floor(west), math.floor(east) + 1):
            yield COPERNICUS.format(ns="N" if lat >= 0 else "S", lat=abs(lat), ew="E" if lon >= 0 else "W", lon=abs(lon))


def write(path, data, transform, crs, nodata=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with rasterio.open(path, "w", driver="GTiff", width=data.shape[1], height=data.shape[0], count=1, dtype="float32",
                       crs=crs, transform=transform, nodata=nodata, compress="deflate") as out:
        out.write(data.astype(np.float32), 1)


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--margin-m", type=float, default=DEFAULT_MARGIN_M, help="extra ground around the region (default 1000 m)")
    return ap.parse_args(argv)


def fetch_dem(box, dem_path):
    """The Copernicus tiles over the box (west, south, east, north), merged and cut to it."""
    urls = list(copernicus_tiles(*box))
    print("Copernicus tiles:", *urls, sep="\n  ")
    datasets = [rasterio.open(u) for u in urls]
    data, transform = merge(datasets, bounds=box, nodata=tc.NODATA)
    crs = datasets[0].crs
    for d in datasets:
        d.close()
    write(dem_path, data[0], transform, crs, nodata=tc.NODATA)
    print("wrote", dem_path, data.shape[1:], "min %.1f max %.1f m" % (np.nanmin(data[0]), np.nanmax(data[0])))


def fetch_geoid(box, geoid_path):
    """The window of the EGM2008 grid around the box."""
    west, south, east, north = box
    with rasterio.open(EGM2008) as ds:
        pad = GEOID_PAD_DEG
        win = from_bounds(west - pad, south - pad, east + pad, north + pad, ds.transform).round_offsets().round_lengths()
        g = ds.read(1, window=win)
        write(geoid_path, g, ds.window_transform(win), ds.crs)
        print("wrote", geoid_path, g.shape, "N %.2f..%.2f m" % (g.min(), g.max()))


def main(argv=None):
    args = parse_args(argv)
    settings = tc.read_settings()
    frame = tc.frame_from_settings(settings)
    box = tc.region_bounds_deg(frame, settings["half_m"], args.margin_m)
    west, south, east, north = box
    print("region box lon %.5f..%.5f lat %.5f..%.5f" % (west, east, south, north))

    with rasterio.Env(**GDAL_REMOTE_ENV):
        fetch_dem(box, tc.COPERNICUS_DEM)
        fetch_geoid(box, tc.EGM2008_GEOID)

    with open(os.path.join(tc.SRC_DIR, tc.ATTRIBUTION_TXT), "w", encoding="utf-8") as f:
        f.write(ATTRIBUTION)


if __name__ == "__main__":
    main()
