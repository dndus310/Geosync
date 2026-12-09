"""Builds a 3D Tiles 1.1 tileset (glTF .glb content) from the baked surface, for Cesium on clients.

  Tools/.venv/Scripts/python.exe Tools/terrain/make_tiles.py [--ortho ORTHO.tif] [--tex 256]

The mesh vertices are the baked grid vertices (Saved/Terrain/bake), turned into ECEF with the same
frame as the server, so what players see is the surface they collide with. Quadtree: every tile has
64 x 64 vertices; the leaves use every grid vertex, each level up uses every 2nd, 4th, ... vertex.

Texture: --ortho samples an orthophoto in any CRS (NGII 25/51 cm orthophoto in EPSG:5186, ...);
without it the tiles get a shaded relief made from the heights.

Output Saved/Terrain/tiles/tileset.json and tiles/*.glb. Serve the folder with serve_tiles.py and
keep it inside Korea: do not upload data derived from NGII products to an overseas service.
"""

import argparse
import io
import json
import os
import shutil
import struct

import numpy as np
from PIL import Image

import terrain_common as tc

TILE_QUADS = tc.TILE_QUADS
TILE_VERTS = TILE_QUADS + 1
GENERATOR = "GeoSync50 make_tiles.py"
TILESET_VERSION = "1.1"
GLTF_VERSION = "2.0"

DEFAULT_TEXTURE_PX = 256
TEXTURE_JPEG_QUALITY = 85

SKIRT_MIN_M = 5.0              # skirts hide the seams between levels of detail
SKIRT_PER_GEOMETRIC_ERROR = 2.0
REGION_HEIGHT_MARGIN_M = 1.0   # bounding regions are this much taller than the vertices they hold
ROOT_ERROR_FACTOR = 2.0        # the tileset's geometric error from the root tile's
ROOT_ERROR_MIN_M = 100.0

# Shaded relief (the texture without --ortho)
RELIEF_SUN = (-0.5, 0.5, 0.7071)   # (east, north, up): from the north-west, 45 degrees up
RELIEF_STOPS_M = (0.0, 40.0, 120.0, 250.0, 400.0)
RELIEF_COLORS = ((0.45, 0.55, 0.40), (0.55, 0.62, 0.42), (0.47, 0.55, 0.33), (0.55, 0.48, 0.36), (0.85, 0.82, 0.78))
RELIEF_AMBIENT = 0.35
RELIEF_DIFFUSE = 0.85

# glTF / OpenGL enums
GL_ARRAY_BUFFER = 34962
GL_ELEMENT_ARRAY_BUFFER = 34963
GL_FLOAT = 5126
GL_UNSIGNED_SHORT = 5123
GL_LINEAR = 9729
GL_LINEAR_MIPMAP_LINEAR = 9987
GL_CLAMP_TO_EDGE = 33071
GLB_ALIGN = 4


def load_bake(bake_dir):
    info = tc.load_bake_info(bake_dir)
    lat, lon = tc.load_bake_lat_lon(bake_dir, info)
    return info, tc.load_bake_surface(bake_dir, info), lat, lon


def bilinear(img, gy, gx):
    """img [h, w, c] sampled at fractional (row, col) arrays."""
    h, w = img.shape[:2]
    gy = np.clip(gy, 0, h - 1)
    gx = np.clip(gx, 0, w - 1)
    y0 = np.minimum(np.floor(gy).astype(int), h - 2)
    x0 = np.minimum(np.floor(gx).astype(int), w - 2)
    fy = (gy - y0)[..., None]
    fx = (gx - x0)[..., None]
    return (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x0 + 1] * fx * (1 - fy)
            + img[y0 + 1, x0] * (1 - fx) * fy + img[y0 + 1, x0 + 1] * fx * fy)


def relief_colors(Z, spacing_cm, H):
    """Hypsometric tint plus hillshade, per grid vertex, RGB in 0..1."""
    dzdy, dzdx = np.gradient(Z, spacing_cm)  # rows run south, columns east
    # Sun from the north-west, 45 degrees up. Surface normal (east, north, up) = (-dz/dx, +dz/dy, 1).
    nx, ny, nz = -dzdx, dzdy, np.ones_like(Z)
    norm = np.sqrt(nx * nx + ny * ny + nz * nz)
    sun = np.array(RELIEF_SUN)
    shade = np.clip((nx * sun[0] + ny * sun[1] + nz * sun[2]) / norm, 0, 1)
    stops = np.array(RELIEF_STOPS_M)
    cols = np.array(RELIEF_COLORS)
    tint = np.stack([np.interp(H, stops, cols[:, k]) for k in range(3)], -1)
    return np.clip(tint * (RELIEF_AMBIENT + RELIEF_DIFFUSE * shade[..., None]), 0, 1)


class ReliefTexture:
    """Tile textures from the heights: tint by elevation, shaded."""
    label = "shaded relief"

    def __init__(self, Z, spacing_cm, elevation_m):
        self.colors = relief_colors(Z, spacing_cm, elevation_m)

    def at_grid(self, gy, gx, lat, lon):
        """RGB in 0..1 at fractional grid (row, col) arrays."""
        return bilinear(self.colors, gy, gx)


class OrthoTexture:
    """Tile textures from an orthophoto in any CRS."""

    def __init__(self, path):
        self.label = "orthophoto " + path
        self.sampler = OrthoSampler(path)

    def at_grid(self, gy, gx, lat, lon):
        tl = bilinear(np.stack([lat, lon], -1), gy, gx)
        return self.sampler.sample(tl[..., 1], tl[..., 0])


class OrthoSampler:
    def __init__(self, path):
        import rasterio
        from pyproj import CRS, Transformer
        with rasterio.open(path) as ds:
            bands = [1, 2, 3] if ds.count >= 3 else [1, 1, 1]
            # Kept in the file's type (a 1 m orthophoto of the region is about 1.5 GB as bytes, 8x that as floats).
            self.data = np.stack([ds.read(b) for b in bands], -1)
            self.scale = 1.0 / (255.0 if ds.dtypes[0] == "uint8" else max(float(self.data.max()), 1.0))
            self.inv = ~ds.transform
            self.to_src = Transformer.from_crs(CRS.from_epsg(tc.EPSG_WGS84), CRS.from_user_input(ds.crs.to_wkt()), always_xy=True)

    def sample(self, lon, lat):
        x, y = self.to_src.transform(lon, lat)
        col, row = self.inv * (np.asarray(x), np.asarray(y))
        return bilinear(self.data, row - 0.5, col - 0.5) * self.scale


def write_glb(path, positions, normals, uvs, indices, jpeg, translation):
    """Minimal glTF 2.0 binary: one mesh, one textured unlit-ish PBR material, Y-up as glTF requires."""
    def pad4(b, fill=b"\0"):
        return b + fill * ((GLB_ALIGN - len(b) % GLB_ALIGN) % GLB_ALIGN)

    # (bytes, buffer view target); the image has no target
    blobs = [(positions.astype("<f4").tobytes(), GL_ARRAY_BUFFER), (normals.astype("<f4").tobytes(), GL_ARRAY_BUFFER),
             (uvs.astype("<f4").tobytes(), GL_ARRAY_BUFFER), (indices.astype("<u2").tobytes(), GL_ELEMENT_ARRAY_BUFFER),
             (jpeg, None)]
    views, binary = [], b""
    for b, target in blobs:
        binary = pad4(binary)
        view = {"buffer": 0, "byteOffset": len(binary), "byteLength": len(b)}
        if target is not None:
            view["target"] = target
        views.append(view)
        binary += b
    binary = pad4(binary)
    nv = len(positions)
    gltf = {
        "asset": {"version": GLTF_VERSION, "generator": GENERATOR},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "translation": [float(t) for t in translation]}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0, "roughnessFactor": 1.0}}],
        "textures": [{"sampler": 0, "source": 0}],
        "samplers": [{"magFilter": GL_LINEAR, "minFilter": GL_LINEAR_MIPMAP_LINEAR, "wrapS": GL_CLAMP_TO_EDGE,
                      "wrapT": GL_CLAMP_TO_EDGE}],
        "images": [{"bufferView": 4, "mimeType": "image/jpeg"}],
        "accessors": [
            {"bufferView": 0, "componentType": GL_FLOAT, "count": nv, "type": "VEC3",
             "min": positions.min(0).tolist(), "max": positions.max(0).tolist()},
            {"bufferView": 1, "componentType": GL_FLOAT, "count": nv, "type": "VEC3"},
            {"bufferView": 2, "componentType": GL_FLOAT, "count": nv, "type": "VEC2"},
            {"bufferView": 3, "componentType": GL_UNSIGNED_SHORT, "count": len(indices), "type": "SCALAR"},
        ],
        "bufferViews": views,
        "buffers": [{"byteLength": len(binary)}],
    }
    js = pad4(json.dumps(gltf, separators=(",", ":")).encode("utf-8"), b" ")
    with open(path, "wb") as f:
        f.write(struct.pack("<III", tc.GLB_MAGIC, tc.GLB_VERSION, 12 + 8 + len(js) + 8 + len(binary)))
        f.write(struct.pack("<II", len(js), tc.GLB_CHUNK_JSON) + js)
        f.write(struct.pack("<II", len(binary), tc.GLB_CHUNK_BIN) + binary)


def to_gltf(v):
    """3D Tiles is Z-up, glTF is Y-up: runtimes rotate glTF (x, y, z) to (x, -z, y), so store (x, z, -y)."""
    return np.stack([v[..., 0], v[..., 2], -v[..., 1]], -1)


def grid_triangles(m):
    idx = np.arange(m * m).reshape(m, m)
    a, b, c, d = idx[:-1, :-1], idx[1:, :-1], idx[:-1, 1:], idx[1:, 1:]  # a NW, b SW, c NE, d SE
    # Split along a-d (north-west to south-east) like Unreal's Landscape, so the visible triangles are the
    # collision triangles (import_terrain.py measures this). Counter-clockwise seen from above.
    return np.stack([a, b, d, a, d, c], -1).reshape(-1)


def border_ring(m):
    """Vertex indices around a m x m grid, counter-clockwise seen from above with north up
    (north-east corner first, then west along the north edge, south, east, north)."""
    top = [(0, i) for i in range(m)]
    right = [(j, m - 1) for j in range(1, m)]
    bottom = [(m - 1, i) for i in range(m - 2, -1, -1)]
    left = [(j, 0) for j in range(m - 2, 0, -1)]
    return [j * m + i for j, i in top[::-1] + left[::-1] + bottom[::-1] + right[::-1]]


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bake", default=tc.BAKE_DIR)
    ap.add_argument("--ortho", help="orthophoto GeoTIFF (any CRS); default: shaded relief")
    ap.add_argument("--tex", type=int, default=DEFAULT_TEXTURE_PX, help="texture size per tile (px)")
    ap.add_argument("--out", default=tc.TILES_DIR)
    return ap.parse_args(argv)


def quadtree_levels(quads):
    """Levels below the root for a grid of this many quads a side (it must be 63 * 2^k)."""
    if quads % TILE_QUADS:
        raise SystemExit("grid quads %d is not a multiple of %d" % (quads, TILE_QUADS))
    levels = int(round(np.log2(quads // TILE_QUADS)))
    if TILE_QUADS << levels != quads:
        raise SystemExit("grid quads %d is not 63 * 2^k" % quads)
    return levels


def skirt_triangles(ring_idx, first_skirt_vertex):
    """Two triangles per border edge, between the border ring and its lowered copy."""
    r = len(ring_idx)
    tris = []
    for k in range(r):
        a, b = ring_idx[k], ring_idx[(k + 1) % r]
        sa, sb = first_skirt_vertex + k, first_skirt_vertex + (k + 1) % r
        tris += [a, sa, b, b, sa, sb]
    return np.array(tris, dtype=np.int64)


class TileBuilder:
    """Writes the quadtree of .glb tiles for one baked surface and returns the tileset nodes."""

    def __init__(self, ecef, Z, lat, lon, levels, texture, tex_px, out_dir):
        self.ecef, self.Z, self.lat, self.lon = ecef, Z, lat, lon
        self.levels, self.texture, self.tex_px, self.out_dir = levels, texture, tex_px, out_dir
        self.tri = grid_triangles(TILE_VERTS)
        self.ring = border_ring(TILE_VERTS)
        self.tiles = 0
        self.bytes = 0

    def geometric_error(self, sl, i0, j0, span, step):
        """How far the full-resolution surface strays from this tile's coarser mesh (m)."""
        if step <= 1:
            return 0.0
        full = self.Z[j0:j0 + span + 1, i0:i0 + span + 1]
        gy, gx = np.mgrid[0:span + 1, 0:span + 1] / step
        coarse = bilinear(self.Z[sl][..., None], gy, gx)[..., 0]
        return float(np.max(np.abs(full - coarse))) / tc.CM_PER_M

    def texture_jpeg(self, i0, j0, span):
        # Texel centres mapped onto this tile's part of the grid.
        t = (np.arange(self.tex_px) + 0.5) / self.tex_px * span
        gy, gx = np.meshgrid(j0 + t, i0 + t, indexing="ij")
        rgb = self.texture.at_grid(gy, gx, self.lat, self.lon)
        buf = io.BytesIO()
        Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(buf, "JPEG", quality=TEXTURE_JPEG_QUALITY)
        return buf.getvalue()

    def build(self, level, tx, ty):
        step = 1 << (self.levels - level)
        span = TILE_QUADS * step
        i0, j0 = tx * span, ty * span
        sl = (slice(j0, j0 + span + 1, step), slice(i0, i0 + span + 1, step))
        P = self.ecef[sl]
        m = TILE_VERTS
        geom_err = self.geometric_error(sl, i0, j0, span, step)

        # Normals from the grid in ECEF: d/dcol points east, d/drow points south; east x north = up.
        d_row = np.gradient(P, axis=0)
        d_col = np.gradient(P, axis=1)
        nrm = np.cross(d_row, d_col)
        nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)

        center = P.reshape(-1, 3).mean(0)
        skirt = max(SKIRT_MIN_M, SKIRT_PER_GEOMETRIC_ERROR * geom_err)
        down = center / np.linalg.norm(center) * skirt  # along the geocentric direction (close to the normal)
        pos = (P.reshape(-1, 3) - center)
        nrm = nrm.reshape(-1, 3)
        uv = np.stack(np.meshgrid(np.linspace(0, 1, m), np.linspace(0, 1, m)), -1).reshape(-1, 2)
        # Skirt: copy of the border, lowered, stitched to it so LOD seams never show the sky.
        ring_idx = np.array(self.ring)
        k0 = len(pos)
        pos = np.vstack([pos, pos[ring_idx] - down])
        nrm = np.vstack([nrm, nrm[ring_idx]])
        uv = np.vstack([uv, uv[ring_idx]])
        idx = np.concatenate([self.tri, skirt_triangles(ring_idx, k0)])

        name = "%s/%d_%d_%d.glb" % (tc.TILE_CONTENT_DIR, level, tx, ty)
        path = os.path.join(self.out_dir, name)
        write_glb(path, to_gltf(pos), to_gltf(nrm), uv, idx, self.texture_jpeg(i0, j0, span), to_gltf(center))
        self.tiles += 1
        self.bytes += os.path.getsize(path)

        # Bounding region from every full-resolution vertex under the tile, skirt included.
        full_lat = self.lat[j0:j0 + span + 1, i0:i0 + span + 1]
        full_lon = self.lon[j0:j0 + span + 1, i0:i0 + span + 1]
        _, _, hh = tc.ecef_to_geodetic(self.ecef[j0:j0 + span + 1, i0:i0 + span + 1])
        region = [np.radians(full_lon.min()), np.radians(full_lat.min()), np.radians(full_lon.max()), np.radians(full_lat.max()),
                  float(hh.min()) - skirt - REGION_HEIGHT_MARGIN_M, float(hh.max()) + REGION_HEIGHT_MARGIN_M]
        node = {"boundingVolume": {"region": [float(v) for v in region]}, "geometricError": geom_err, "content": {"uri": name}}
        if level < self.levels:
            node["refine"] = "REPLACE"
            node["children"] = [self.build(level + 1, 2 * tx + dx, 2 * ty + dy) for dy in (0, 1) for dx in (0, 1)]
        return node


def main(argv=None):
    args = parse_args(argv)
    info, Z, lat, lon = load_bake(args.bake)
    o = info["origin"]
    frame = tc.Frame(o["lat"], o["lon"], o["h"])
    n = info["grid"]["verts"]
    levels = quadtree_levels(n - 1)
    sp = info["grid"]["spacing_cm"]
    x0, y0 = info["grid"]["first_vertex_cm"]
    axis_x = x0 + np.arange(n) * sp
    axis_y = y0 + np.arange(n) * sp
    X, Y = np.meshgrid(axis_x, axis_y)
    ecef = frame.unreal_to_ecef(np.stack([X, Y, Z], -1))
    H = Z / 100.0  # only for the relief tint; close enough to height above the origin

    texture = (OrthoTexture(args.ortho) if args.ortho
               else ReliefTexture(Z, sp, H + o["h"] - info["stats"]["geoid_m_mean"]))

    if os.path.isdir(args.out):
        shutil.rmtree(args.out)
    os.makedirs(os.path.join(args.out, tc.TILE_CONTENT_DIR))
    builder = TileBuilder(ecef, Z, lat, lon, levels, texture, args.tex, args.out)
    root = builder.build(0, 0, 0)
    tileset = {
        "asset": {"version": TILESET_VERSION, "generator": GENERATOR},
        "geometricError": max(root["geometricError"] * ROOT_ERROR_FACTOR, ROOT_ERROR_MIN_M),
        "root": root,
        "extras": {"origin": o, "grid_verts": n, "texture": texture.label},
    }
    with open(os.path.join(args.out, tc.TILESET_JSON), "w", encoding="utf-8") as f:
        json.dump(tileset, f, separators=(",", ":"))
    print("levels %d, tiles %d, %.1f MB, root geometric error %.2f m" % (levels + 1, builder.tiles, builder.bytes / 1e6, root["geometricError"]))
    print("wrote", args.out)


if __name__ == "__main__":
    main()
