"""
Builds the compact basemap used by the DLM Flight Board.

Downloads Natural Earth 1:10m layers (public domain, https://www.naturalearthdata.com),
clips them to the Toronto / Timmins / Detour Lake region, simplifies the geometry
and writes a small binary file the app loads at start-up.

Usage:
    python -I Tools/build_map.py --cache Tools/.ne_cache --out DLMFlightBoard/Assets/Map/region.dlmmap

Only needs the Python standard library. The cache folder can be deleted after a build.
"""
import argparse
import json
import os
import struct
import sys
import urllib.request

BASE = "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/"

# Region we keep (lon/lat degrees). Generous so the map never shows an empty edge.
MIN_LON, MAX_LON = -90.0, -70.0
MIN_LAT, MAX_LAT = 41.0, 55.5

# Douglas-Peucker tolerance in degrees (~0.004 deg = ~400 m, well under a pixel on a TV)
TOL = 0.004

LAYER_LAND, LAYER_LAKES, LAYER_RIVERS, LAYER_BORDERS, LAYER_ROADS, LAYER_PLACES = 1, 2, 3, 4, 5, 6
GEOM_POLY, GEOM_LINE, GEOM_POINT = 1, 2, 3

SOURCES = {
    "land": "ne_10m_land.geojson",
    "lakes": "ne_10m_lakes.geojson",
    "lakes_na": "ne_10m_lakes_north_america.geojson",
    "admin1": "ne_10m_admin_1_states_provinces_lines.geojson",
    "admin0": "ne_10m_admin_0_boundary_lines_land.geojson",
    "rivers": "ne_10m_rivers_lake_centerlines.geojson",
    "rivers_na": "ne_10m_rivers_north_america.geojson",
    "roads": "ne_10m_roads.geojson",
    "places": "ne_10m_populated_places_simple.geojson",
}


def fetch(cache, name):
    path = os.path.join(cache, name)
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return path
    url = BASE + name
    print(f"  downloading {name} ...", flush=True)
    tmp = path + ".part"
    with urllib.request.urlopen(url, timeout=120) as r, open(tmp, "wb") as f:
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            f.write(chunk)
    os.replace(tmp, path)
    return path


def load(cache, key):
    with open(fetch(cache, SOURCES[key]), "r", encoding="utf-8") as f:
        return json.load(f)["features"]


# ---------------------------------------------------------------- geometry helpers

def bbox_of(coords):
    xs = [c[0] for c in coords]
    ys = [c[1] for c in coords]
    return min(xs), min(ys), max(xs), max(ys)


def bbox_hits(b):
    return not (b[2] < MIN_LON or b[0] > MAX_LON or b[3] < MIN_LAT or b[1] > MAX_LAT)


def clip_ring(ring):
    """Sutherland-Hodgman clip of a closed ring against the region rectangle."""
    def clip(pts, inside, intersect):
        out = []
        if not pts:
            return out
        prev = pts[-1]
        for cur in pts:
            if inside(cur):
                if not inside(prev):
                    out.append(intersect(prev, cur))
                out.append(cur)
            elif inside(prev):
                out.append(intersect(prev, cur))
            prev = cur
        return out

    def ix_x(x):
        return lambda a, b: (x, a[1] + (b[1] - a[1]) * (x - a[0]) / (b[0] - a[0]))

    def ix_y(y):
        return lambda a, b: (a[0] + (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]), y)

    pts = [(p[0], p[1]) for p in ring]
    if len(pts) > 1 and pts[0] == pts[-1]:
        pts = pts[:-1]
    pts = clip(pts, lambda p: p[0] >= MIN_LON, ix_x(MIN_LON))
    pts = clip(pts, lambda p: p[0] <= MAX_LON, ix_x(MAX_LON))
    pts = clip(pts, lambda p: p[1] >= MIN_LAT, ix_y(MIN_LAT))
    pts = clip(pts, lambda p: p[1] <= MAX_LAT, ix_y(MAX_LAT))
    return pts


def inside(p):
    return MIN_LON <= p[0] <= MAX_LON and MIN_LAT <= p[1] <= MAX_LAT


def clip_line(line):
    """Split a polyline into the runs that fall inside the region (keeping one point past each edge)."""
    runs, cur = [], []
    n = len(line)
    for i, p in enumerate(line):
        p = (p[0], p[1])
        if inside(p):
            if not cur and i > 0:
                cur.append((line[i - 1][0], line[i - 1][1]))
            cur.append(p)
        else:
            if cur:
                cur.append(p)
                runs.append(cur)
                cur = []
    if cur:
        runs.append(cur)
    return [r for r in runs if len(r) >= 2]


def dp(points, tol):
    """Iterative Douglas-Peucker."""
    if len(points) < 3:
        return points
    keep = [False] * len(points)
    keep[0] = keep[-1] = True
    stack = [(0, len(points) - 1)]
    tol2 = tol * tol
    while stack:
        a, b = stack.pop()
        ax, ay = points[a]
        bx, by = points[b]
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy
        best, idx = -1.0, -1
        for i in range(a + 1, b):
            px, py = points[i]
            if L2 == 0:
                d2 = (px - ax) ** 2 + (py - ay) ** 2
            else:
                t = ((px - ax) * dx + (py - ay) * dy) / L2
                t = max(0.0, min(1.0, t))
                qx, qy = ax + t * dx, ay + t * dy
                d2 = (px - qx) ** 2 + (py - qy) ** 2
            if d2 > best:
                best, idx = d2, i
        if best > tol2 and idx > 0:
            keep[idx] = True
            stack.append((a, idx))
            stack.append((idx, b))
    return [p for p, k in zip(points, keep) if k]


def polygons_of(geom):
    if geom is None:
        return []
    t = geom["type"]
    if t == "Polygon":
        return [geom["coordinates"]]
    if t == "MultiPolygon":
        return geom["coordinates"]
    return []


def lines_of(geom):
    if geom is None:
        return []
    t = geom["type"]
    if t == "LineString":
        return [geom["coordinates"]]
    if t == "MultiLineString":
        return geom["coordinates"]
    return []


def ring_area_deg(r):
    a = 0.0
    for i in range(len(r)):
        x1, y1 = r[i]
        x2, y2 = r[(i + 1) % len(r)]
        a += x1 * y2 - x2 * y1
    return abs(a) * 0.5


# ---------------------------------------------------------------- layer builders

def build_polys(features, min_area=0.0, keep=lambda p: True):
    out = []
    for f in features:
        props = f.get("properties") or {}
        if not keep(props):
            continue
        for poly in polygons_of(f.get("geometry")):
            if not poly or not bbox_hits(bbox_of(poly[0])):
                continue
            parts = []
            for ring in poly:
                c = clip_ring(ring)
                if len(c) < 3:
                    continue
                c = dp(c + [c[0]], TOL)[:-1]
                if len(c) < 3 or ring_area_deg(c) < min_area:
                    continue
                parts.append(c)
            if parts:
                name = props.get("name") or props.get("NAME") or ""
                rank = int(props.get("scalerank") or 0)
                out.append((rank, name, 0, parts))
    return out


def build_lines(features, klass=lambda p: 0, keep=lambda p: True):
    out = []
    for f in features:
        props = f.get("properties") or {}
        if not keep(props):
            continue
        for line in lines_of(f.get("geometry")):
            if len(line) < 2 or not bbox_hits(bbox_of(line)):
                continue
            parts = [dp(run, TOL) for run in clip_line(line)]
            parts = [p for p in parts if len(p) >= 2]
            if parts:
                name = str(props.get("name") or props.get("NAME") or "")
                out.append((klass(props), name, 0, parts))
    return out


def road_class(p):
    t = (p.get("type") or "").lower()
    if p.get("expressway") == 1 or "major" in t:
        return 1
    if "secondary" in t:
        return 2
    return 3


def build_places(features):
    out = []
    for f in features:
        p = f.get("properties") or {}
        g = f.get("geometry") or {}
        if g.get("type") != "Point":
            continue
        lon, lat = g["coordinates"][:2]
        if not inside((lon, lat)):
            continue
        rank = int(p.get("scalerank") or 10)
        pop = int(p.get("pop_max") or 0)
        out.append((min(rank, 255), p.get("name") or "", max(0, pop), [[(lon, lat)]]))
    return out


# ---------------------------------------------------------------- writer

def write(path, layers):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"DLMMAP1\0")
        f.write(struct.pack("<I", len(layers)))
        for layer_id, geom_type, feats in layers:
            f.write(struct.pack("<BBI", layer_id, geom_type, len(feats)))
            for klass, name, value, parts in feats:
                nb = name.encode("utf-8")[:65535]
                f.write(struct.pack("<BH", klass & 0xFF, len(nb)))
                f.write(nb)
                f.write(struct.pack("<II", value & 0xFFFFFFFF, len(parts)))
                for part in parts:
                    f.write(struct.pack("<I", len(part)))
                    f.write(b"".join(struct.pack("<ff", x, y) for x, y in part))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache", required=True, help="folder for the raw Natural Earth downloads")
    ap.add_argument("--out", required=True, help="output .dlmmap file")
    ap.add_argument("--no-roads", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.cache, exist_ok=True)

    print("Land ...", flush=True)
    land = build_polys(load(a.cache, "land"), min_area=0.0005)
    print("Lakes ...", flush=True)
    lakes = build_polys(load(a.cache, "lakes"), min_area=0.0004) + \
        build_polys(load(a.cache, "lakes_na"), min_area=0.0004)
    print("Rivers ...", flush=True)
    rivers = build_lines(load(a.cache, "rivers"), klass=lambda p: int(p.get("scalerank") or 9),
                         keep=lambda p: (p.get("featurecla") or "").lower().startswith("river")) + \
        build_lines(load(a.cache, "rivers_na"), klass=lambda p: int(p.get("scalerank") or 12),
                    keep=lambda p: (p.get("featurecla") or "").lower().startswith("river"))
    print("Borders ...", flush=True)
    borders = build_lines(load(a.cache, "admin0"), klass=lambda p: 0) + \
        build_lines(load(a.cache, "admin1"), klass=lambda p: 1)
    roads = []
    if not a.no_roads:
        print("Roads ...", flush=True)
        roads = build_lines(load(a.cache, "roads"), klass=road_class,
                            keep=lambda p: (p.get("featurecla") or "").lower() == "road")
    print("Places ...", flush=True)
    places = build_places(load(a.cache, "places"))

    layers = [
        (LAYER_LAND, GEOM_POLY, land),
        (LAYER_LAKES, GEOM_POLY, lakes),
        (LAYER_RIVERS, GEOM_LINE, rivers),
        (LAYER_BORDERS, GEOM_LINE, borders),
        (LAYER_ROADS, GEOM_LINE, roads),
        (LAYER_PLACES, GEOM_POINT, places),
    ]
    write(a.out, layers)
    for (lid, _, feats), nm in zip(layers, ["land", "lakes", "rivers", "borders", "roads", "places"]):
        pts = sum(len(p) for _, _, _, parts in feats for p in parts)
        print(f"  {nm:8s} {len(feats):5d} features {pts:7d} points")
    print(f"Wrote {a.out} ({os.path.getsize(a.out) // 1024} KB)")


if __name__ == "__main__":
    sys.exit(main())
