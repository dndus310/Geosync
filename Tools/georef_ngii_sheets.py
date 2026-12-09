"""World files (.tfw) for NGII orthophoto sheets that were downloaded without them.

    Tools/.venv/Scripts/python.exe -I Tools/georef_ngii_sheets.py <folder with (B060)정사영상_2025_37612028.tif ...>
        [--out Saved/Terrain/ngii_in/ortho] [--gsd 0.25] [--margin-m 50] [--snap-m 3] [--crs EPSG:5186]

An NGII orthophoto sheet (국토정보플랫폼, 1:5,000 도엽) is a plain TIFF: its position comes in a .tfw file
next to it. When that file is missing, the sheet number in the file name still says where the picture is:

    37612028 = 37 N, 12x E (6 -> 126), 1:50,000 sheet 12 of 16 (4 x 4, 15' each, from the north-west),
               1:5,000 sheet 028 of 100 (10 x 10, 1.5' each, from the north-west)

The picture covers that 1.5' x 1.5' cell in the sheet's TM coordinate system, widened by a margin on every
side and rounded to a whole grid step. The rule is checked, not assumed: the picture's width and height in
pixels must be exactly what the rule gives, otherwise no world file is written for it (ask for the .tfw).
Checked on five 2025 sheets (25 cm): all ten sizes matched, and the overlaps of neighbouring sheets, matched
by their pixels, agreed with the positions to the pixel.

With --out the pictures are hard-linked there (no copy; a copy when the folder is on another drive) and the
world files are written next to the links, so the download folder stays as it was. Output goes to
Tools/make_detail_imagery.py with --crs.
"""
import argparse
import os
import re
import shutil
import sys
import xml.etree.ElementTree as ET
from dataclasses import dataclass
from pathlib import Path

from PIL import Image
from pyproj import Transformer


@dataclass(frozen=True)
class SheetRule:
    """How a sheet number maps to ground, and how the picture is cut around it."""
    crs: str = "EPSG:5186"        # Korea 2000 / Central Belt 2010 (중부원점, GRS80 TM, 200000 / 600000)
    gsd_m: float = 0.25           # metres per pixel when the metadata file does not say
    margin_m: float = 50.0        # the picture reaches this far beyond the sheet's cell
    snap_m: float = 3.0           # picture edges are whole multiples of this
    cells_50k: int = 4            # 1:50,000 sheets per degree, each way
    cells_5k: int = 10            # 1:5,000 sheets per 1:50,000 sheet, each way


DEFAULT_RULE = SheetRule()
GEOGRAPHIC_CRS = "EPSG:4326"
LONGITUDE_BASE = 120              # the sheet number's third digit counts degrees east of this
SHEET_NUMBER = re.compile(r"(?<!\d)(\d{2})(\d)(\d{2})(\d{3})(?!\d)")
PICTURE_EXT = (".tif", ".tiff")
WORLD_EXT = ".tfw"
METADATA_GSD_TAG = "지상표본거리"
METADATA_SHEET_TAG = "해당도엽번호"


def sheet_cell(number: str, rule: SheetRule) -> tuple[float, float, float, float]:
    """(west, south, east, north) in degrees of a 1:5,000 sheet number such as 37612028."""
    m = SHEET_NUMBER.fullmatch(number)
    if not m:
        raise ValueError(f"not a 1:5,000 sheet number: {number}")
    lat, lon_digit, i50, i5 = int(m[1]), int(m[2]), int(m[3]) - 1, int(m[4]) - 1
    if not (0 <= i50 < rule.cells_50k ** 2 and 0 <= i5 < rule.cells_5k ** 2):
        raise ValueError(f"sheet index out of range in {number}")
    step50 = 1.0 / rule.cells_50k
    step5 = step50 / rule.cells_5k
    north = lat + 1 - (i50 // rule.cells_50k) * step50 - (i5 // rule.cells_5k) * step5
    west = LONGITUDE_BASE + lon_digit + (i50 % rule.cells_50k) * step50 + (i5 % rule.cells_5k) * step5
    return west, north - step5, west + step5, north


def picture_extent(number: str, rule: SheetRule) -> tuple[float, float, float, float]:
    """(xmin, ymin, xmax, ymax) of the sheet's picture in the rule's coordinate system."""
    west, south, east, north = sheet_cell(number, rule)
    to_tm = Transformer.from_crs(GEOGRAPHIC_CRS, rule.crs, always_xy=True)
    xs, ys = zip(*(to_tm.transform(lon, lat) for lon, lat in ((west, south), (east, south), (east, north), (west, north))))

    def snap(value: float) -> float:
        return round(value / rule.snap_m) * rule.snap_m

    return snap(min(xs) - rule.margin_m), snap(min(ys) - rule.margin_m), snap(max(xs) + rule.margin_m), snap(max(ys) + rule.margin_m)


def world_file_text(extent: tuple[float, float, float, float], gsd_m: float) -> str:
    """The six lines of a world file for a north-up picture: pixel size, no rotation, centre of the top-left pixel."""
    xmin, _, _, ymax = extent
    values = (gsd_m, 0.0, 0.0, -gsd_m, xmin + gsd_m / 2, ymax - gsd_m / 2)
    return "".join(f"{v:.10f}\n" for v in values)


def sheet_number_of(path: Path) -> str | None:
    found = SHEET_NUMBER.findall(path.stem)
    return "".join(found[-1]) if found else None


def metadata_gsd(folder: Path, number: str) -> float | None:
    """지상표본거리 from the sheet's metadata XML, when the folder has one."""
    for xml in folder.glob("*.xml"):
        try:
            root = ET.parse(xml).getroot()
        except ET.ParseError:
            continue
        if (root.findtext(f".//{METADATA_SHEET_TAG}") or "").strip() == number:
            text = (root.findtext(f".//{METADATA_GSD_TAG}") or "").strip()
            return float(text) if text else None
    return None


def picture_size(path: Path) -> tuple[int, int]:
    Image.MAX_IMAGE_PIXELS = None  # sheets are about 100 megapixels; only the header is read
    with Image.open(path) as im:
        return im.size


def link_or_copy(source: Path, target: Path) -> str:
    if target.exists():
        return "kept"
    try:
        os.link(source, target)
        return "linked"
    except OSError:
        shutil.copy2(source, target)
        return "copied"


@dataclass(frozen=True)
class SheetResult:
    name: str
    number: str | None
    ok: bool
    note: str


def georeference(picture: Path, out_dir: Path | None, rule: SheetRule, gsd_override: float | None) -> SheetResult:
    number = sheet_number_of(picture)
    if not number:
        return SheetResult(picture.name, None, False, "no 8-digit sheet number in the name")
    gsd = gsd_override or metadata_gsd(picture.parent, number) or rule.gsd_m
    try:
        extent = picture_extent(number, rule)
    except ValueError as error:
        return SheetResult(picture.name, number, False, str(error))
    expected = (round((extent[2] - extent[0]) / gsd), round((extent[3] - extent[1]) / gsd))
    actual = picture_size(picture)
    if actual != expected:
        return SheetResult(picture.name, number, False,
                           f"size {actual[0]}x{actual[1]} px is not the {expected[0]}x{expected[1]} px the sheet rule gives: needs its .tfw")
    target = picture
    how = "in place"
    if out_dir:
        out_dir.mkdir(parents=True, exist_ok=True)
        target = out_dir / f"ortho_{number}{picture.suffix.lower()}"
        how = link_or_copy(picture, target)
    target.with_suffix(WORLD_EXT).write_text(world_file_text(extent, gsd), encoding="ascii")
    return SheetResult(picture.name, number, True,
                       f"{actual[0]}x{actual[1]} px at {gsd} m, x {extent[0]:.0f}..{extent[2]:.0f} y {extent[1]:.0f}..{extent[3]:.0f} ({how})")


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder", type=Path, help="folder with the downloaded sheets")
    ap.add_argument("--out", type=Path, default=None, help="link the pictures here and write the world files next to the links")
    ap.add_argument("--gsd", type=float, default=None, help="metres per pixel (default: the metadata XML, else %(default)s)")
    ap.add_argument("--margin-m", type=float, default=DEFAULT_RULE.margin_m)
    ap.add_argument("--snap-m", type=float, default=DEFAULT_RULE.snap_m)
    ap.add_argument("--crs", default=DEFAULT_RULE.crs, help="coordinate system of the sheets (default %(default)s)")
    return ap.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    rule = SheetRule(crs=args.crs, margin_m=args.margin_m, snap_m=args.snap_m)
    pictures = sorted(p for p in args.folder.iterdir() if p.suffix.lower() in PICTURE_EXT)
    if not pictures:
        print(f"no {'/'.join(PICTURE_EXT)} files in {args.folder}")
        return 1
    results = [georeference(p, args.out, rule, args.gsd) for p in pictures]
    for r in results:
        print(f"{'ok  ' if r.ok else 'SKIP'} {r.number or '-':8} {r.note}")
    done = sum(r.ok for r in results)
    print(f"{done} of {len(results)} sheet(s) georeferenced in {rule.crs}" + (f" -> {args.out}" if args.out else ""))
    return 0 if done == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
