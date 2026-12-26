#!/usr/bin/env python3
"""Turn a 3D model, a map or a molecule into a Tektronix 4010/4014 plot file (.plt) that the
board plays with its "plot FILE" command and ndtermx shows in TDV 2200 graphics mode.

Ronny, 11 December 2026: own pictures from free models beside the old Tek4010 plot files.

Input, by the file's ending:
  .stl (binary or text), .obj, .glb   a mesh; only its feature edges are drawn (the two faces
                                      meet at more than --angle degrees, or the edge is open)
  .geojson                            lines and polygons as longitude/latitude (a map)
  .pdb                                ATOM/HETATM records; a line between atoms closer than
                                      1.9 Angstrom (a molecule)
Output: ESC FF (erase), then each line chain as GS and 4-byte addresses (HiY LoY HiX LoX,
10-bit 1024 x 780 space), one picture per frame; with --frames N the model turns about its
upright axis and each frame starts with ESC FF again.

Pure Python, no packages. Usage:
  model_to_plt.py IN OUT.plt [--frames N] [--angle DEG] [--tilt DEG] [--turn DEG]
"""
import argparse
import json
import math
import struct
import sys

ESC_FF = b"\x1b\x0c"
GS = b"\x1d"
WIDTH, HEIGHT = 1024, 780


def tek_address(x, y):
    """4010 address: HiY LoY HiX LoX (Tektronix 4010 manual; same in docs/c/tektronix.md)."""
    x = max(0, min(WIDTH - 1, int(round(x))))
    y = max(0, min(HEIGHT - 1, int(round(y))))
    return bytes([0x20 | (y >> 5), 0x60 | (y & 31), 0x20 | (x >> 5), 0x40 | (x & 31)])


# ---- readers: each gives points [(x, y, z)] and edges [(i, j)] ----

def read_stl(path):
    data = open(path, "rb").read()
    tris = []
    count = struct.unpack_from("<I", data, 80)[0] if len(data) >= 84 else 0
    if len(data) == 84 + count * 50:
        for k in range(count):
            v = struct.unpack_from("<12f", data, 84 + k * 50)
            tris.append((v[3:6], v[6:9], v[9:12]))
    else:
        verts = [tuple(map(float, l.split()[1:4])) for l in data.decode("ascii", "replace").splitlines()
                 if l.strip().startswith("vertex")]
        tris = [tuple(verts[i:i + 3]) for i in range(0, len(verts) - 2, 3)]
    return mesh_from_triangles(tris)


def read_obj(path):
    pts, faces = [], []
    for line in open(path, errors="replace"):
        f = line.split()
        if not f:
            continue
        if f[0] == "v":
            pts.append(tuple(map(float, f[1:4])))
        elif f[0] == "f":
            idx = [int(t.split("/")[0]) for t in f[1:]]
            idx = [(i - 1) if i > 0 else (len(pts) + i) for i in idx]
            for k in range(1, len(idx) - 1):
                faces.append((idx[0], idx[k], idx[k + 1]))
    return mesh_from_faces(pts, faces)


def read_glb(path):
    """glTF 2.0 binary: JSON chunk, BIN chunk; every mesh primitive's POSITION and indices.
    Node transforms are not applied (the model may lie on its side: use --tilt)."""
    data = open(path, "rb").read()
    jlen = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20:20 + jlen])
    bin_start = 20 + jlen + 8
    views, accs = gltf["bufferViews"], gltf["accessors"]

    def accessor(n):
        a = accs[n]
        v = views[a["bufferView"]]
        off = bin_start + v.get("byteOffset", 0) + a.get("byteOffset", 0)
        comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        fmt = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}[a["componentType"]]
        size = struct.calcsize(fmt)
        stride = v.get("byteStride", size * comps)
        return [struct.unpack_from("<" + fmt * comps, data, off + i * stride) for i in range(a["count"])]

    pts, faces = [], []
    for mesh in gltf.get("meshes", []):
        for prim in mesh["primitives"]:
            if prim.get("mode", 4) != 4:
                continue
            base = len(pts)
            p = accessor(prim["attributes"]["POSITION"])
            pts += p
            idx = [i[0] for i in accessor(prim["indices"])] if "indices" in prim else list(range(len(p)))
            faces += [(base + idx[k], base + idx[k + 1], base + idx[k + 2]) for k in range(0, len(idx) - 2, 3)]
    return mesh_from_faces(pts, faces)


def read_geojson(path):
    g = json.load(open(path))
    lines = []

    def walk(geom):
        t, c = geom["type"], geom.get("coordinates")
        if t == "LineString":
            lines.append(c)
        elif t in ("MultiLineString", "Polygon"):
            lines.extend(c)
        elif t == "MultiPolygon":
            for poly in c:
                lines.extend(poly)
        elif t == "GeometryCollection":
            for sub in geom["geometries"]:
                walk(sub)

    for feat in g.get("features", [g]):
        walk(feat.get("geometry", feat))
    pts, edges = [], []
    for ln in lines:
        base = len(pts)
        pts += [(lon, lat, 0.0) for lon, lat, *_ in ln]
        edges += [(base + k, base + k + 1) for k in range(len(ln) - 1)]
    return pts, edges


def read_pdb(path):
    pts = []
    for line in open(path, errors="replace"):
        if line.startswith(("ATOM", "HETATM")):
            pts.append((float(line[30:38]), float(line[38:46]), float(line[46:54])))
    edges = []
    for i in range(len(pts)):
        for j in range(i + 1, len(pts)):
            if sum((pts[i][k] - pts[j][k]) ** 2 for k in range(3)) < 1.9 ** 2:
                edges.append((i, j))
    return pts, edges


# ---- mesh to feature edges ----

def mesh_from_triangles(tris):
    pts, index, faces = [], {}, []
    for tri in tris:
        f = []
        for p in tri:
            key = tuple(round(c, 5) for c in p)
            if key not in index:
                index[key] = len(pts)
                pts.append(key)
            f.append(index[key])
        faces.append(tuple(f))
    return mesh_from_faces(pts, faces)


def normal(pts, f):
    a, b, c = (pts[i] for i in f)
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    length = math.sqrt(sum(x * x for x in n)) or 1.0
    return tuple(x / length for x in n)


FEATURE_ANGLE = 30.0


def mesh_from_faces(pts, faces):
    # weld points at the same place, so faces of separate primitives share their edges
    weld, new_pts, remap = {}, [], []
    for p in pts:
        key = tuple(round(float(c), 4) for c in p)
        if key not in weld:
            weld[key] = len(new_pts)
            new_pts.append(key)
        remap.append(weld[key])
    faces = [tuple(remap[i] for i in f) for f in faces]
    faces = [f for f in faces if len(set(f)) == 3]
    edge_faces = {}
    for n, f in enumerate(faces):
        for a, b in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])):
            edge_faces.setdefault((min(a, b), max(a, b)), []).append(n)
    normals = [normal(new_pts, f) for f in faces]
    limit = math.cos(math.radians(FEATURE_ANGLE))
    edges = []
    for e, fs in edge_faces.items():
        if len(fs) != 2:
            edges.append(e)  # an open edge, or one shared by more than two faces
            continue
        d = sum(normals[fs[0]][k] * normals[fs[1]][k] for k in range(3))
        if d < limit:
            edges.append(e)
    return new_pts, edges


# ---- chains, view and output ----

def chains(edges):
    """Join edges end to end so the beam is not lifted between them."""
    left = {}
    for a, b in edges:
        left.setdefault(a, []).append(b)
        left.setdefault(b, []).append(a)
    out = []
    for start in list(left):
        while left.get(start):
            chain = [start]
            here = start
            while left.get(here):
                nxt = left[here].pop()
                left[nxt].remove(here)
                chain.append(nxt)
                here = nxt
            out.append(chain)
    return out


def frame_bytes(pts, runs, turn, tilt, flat):
    if flat:  # a map: longitude -180..180 across, latitude -90..90 up, plain projection
        view = [(x, y) for x, y, _ in pts]
    else:
        ct, st = math.cos(turn), math.sin(turn)
        cx, sx = math.cos(tilt), math.sin(tilt)
        view3 = []
        for x, y, z in pts:
            x, z = x * ct + z * st, -x * st + z * ct  # turn about the upright axis
            y, z = y * cx - z * sx, y * sx + z * cx  # then tilt towards the viewer
            view3.append((x, y, z))
        depth = max(abs(c) for p in view3 for c in p) * 4 or 1.0
        view = [(x * depth / (depth + z), y * depth / (depth + z)) for x, y, z in view3]
    xs, ys = [p[0] for p in view], [p[1] for p in view]
    span = max(max(xs) - min(xs), (max(ys) - min(ys)) * WIDTH / HEIGHT) or 1.0
    scale = (WIDTH - 40) / span
    mx, my = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    out = bytearray(ESC_FF)
    for run in runs:
        out += GS
        for i in run:
            out += tek_address(WIDTH / 2 + (view[i][0] - mx) * scale, HEIGHT / 2 + (view[i][1] - my) * scale)
    return bytes(out)


def main():
    global FEATURE_ANGLE
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--frames", type=int, default=1, help="pictures of a full turn (default 1)")
    ap.add_argument("--angle", type=float, default=30.0, help="feature edge angle, degrees")
    ap.add_argument("--tilt", type=float, default=20.0, help="tilt towards the viewer, degrees")
    ap.add_argument("--turn", type=float, default=30.0, help="first turn, degrees")
    args = ap.parse_args()
    FEATURE_ANGLE = args.angle
    end = args.input.lower().rsplit(".", 1)[-1]
    reader = {"stl": read_stl, "obj": read_obj, "glb": read_glb, "geojson": read_geojson,
              "json": read_geojson, "pdb": read_pdb}.get(end)
    if reader is None:
        sys.exit("unknown input type: " + end)
    pts, edges = reader(args.input)
    if not edges:
        sys.exit("no lines found")
    runs = chains(edges)
    flat = end in ("geojson", "json")
    out = bytearray()
    for k in range(max(1, args.frames)):
        turn = math.radians(args.turn + 360.0 * k / max(1, args.frames))
        out += frame_bytes(pts, runs, turn, math.radians(args.tilt), flat)
    open(args.output, "wb").write(out)
    print("%s: %d points, %d lines, %d chains, %d frames, %d bytes"
          % (args.output, len(pts), len(edges), len(runs), max(1, args.frames), len(out)))


if __name__ == "__main__":
    main()
