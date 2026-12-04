#!/usr/bin/env python3
"""Builds the shared Kochi Rush world: world.json.

The Godot, Unity and Unreal prototypes all load this one file, so the map,
the car models and the handling numbers are identical in every engine.

Frame used in the file: metres, x = east, y = up, z = south (Godot's frame).
  Unity:  (x, y, z) -> (x, y, -z)
  Unreal: (x, y, z) -> (-z, x, y) * 100   (centimetres, X = north, Y = east)
Headings ("yaw") are compass degrees: 0 = north, 90 = east.
"pitch" is degrees, positive = front end up.
Triangles are wound clockwise seen from the front, which is the front-face
rule in all three engines. Normals are not stored: each engine recomputes them.

Run:  python3 gen_world.py
It writes the same world.json into all three engine projects.
"""
import json
import math
import os
import random

R = random.Random(1996)

# --------------------------------------------------------------------------
# small vector helpers
# --------------------------------------------------------------------------

def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def hdir(h):
    """Unit (x, z) vector for a compass heading in degrees."""
    a = math.radians(h)
    return (math.sin(a), -math.cos(a))


def heading_of(dx, dz):
    return math.degrees(math.atan2(dx, -dz)) % 360.0


def frame(yaw, pitch=0.0):
    """Right, up and forward unit vectors for a heading and a pitch."""
    f = hdir(yaw)
    fwd = (f[0], 0.0, f[1])
    right = (-f[1], 0.0, f[0])  # heading 0 (north) -> right is east
    up = (0.0, 1.0, 0.0)
    p = math.radians(pitch)
    fwd2 = add(mul(fwd, math.cos(p)), mul(up, math.sin(p)))
    up2 = sub(mul(up, math.cos(p)), mul(fwd, math.sin(p)))
    return right, up2, fwd2


# --------------------------------------------------------------------------
# mesh building
# --------------------------------------------------------------------------

class Mesh:
    def __init__(self):
        self.v = []
        self.i = []

    def nverts(self):
        return len(self.v) // 3

    def vert(self, p):
        self.v.extend(p)
        return self.nverts() - 1

    def tri_idx(self, a, b, c, n):
        """Add a triangle of existing vertices, wound clockwise seen from normal n."""
        pa = self.v[a * 3:a * 3 + 3]
        pb = self.v[b * 3:b * 3 + 3]
        pc = self.v[c * 3:c * 3 + 3]
        if dot(cross(sub(pb, pa), sub(pc, pa)), n) > 0:
            b, c = c, b
        self.i.extend((a, b, c))

    def quad(self, p0, p1, p2, p3, n=None):
        """p0..p3 go around the quad. n = outward normal (computed if omitted)."""
        if n is None:
            n = cross(sub(p1, p0), sub(p2, p0))
            # caller did not give a side: treat their order as counter-clockwise from the front
        a = self.vert(p0); b = self.vert(p1); c = self.vert(p2); d = self.vert(p3)
        self.tri_idx(a, b, c, n)
        self.tri_idx(a, c, d, n)

    def tri(self, p0, p1, p2, n):
        a = self.vert(p0); b = self.vert(p1); c = self.vert(p2)
        self.tri_idx(a, b, c, n)

    def box(self, c, size, yaw=0.0, pitch=0.0, bottom=False, top=True):
        r, u, f = frame(yaw, pitch)
        bz = mul(f, -1.0)  # local +z axis points backwards
        hx, hy, hz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0

        def P(x, y, z):
            return add(c, add(mul(r, x), add(mul(u, y), mul(bz, z))))

        faces = [
            (r, [P(hx, -hy, -hz), P(hx, hy, -hz), P(hx, hy, hz), P(hx, -hy, hz)]),
            (mul(r, -1), [P(-hx, -hy, -hz), P(-hx, -hy, hz), P(-hx, hy, hz), P(-hx, hy, -hz)]),
            (u, [P(-hx, hy, -hz), P(-hx, hy, hz), P(hx, hy, hz), P(hx, hy, -hz)]),
            (bz, [P(-hx, -hy, hz), P(hx, -hy, hz), P(hx, hy, hz), P(-hx, hy, hz)]),
            (mul(bz, -1), [P(-hx, -hy, -hz), P(-hx, hy, -hz), P(hx, hy, -hz), P(hx, -hy, -hz)]),
        ]
        if not top:
            faces.pop(2)
        if bottom:
            faces.append((mul(u, -1), [P(-hx, -hy, -hz), P(hx, -hy, -hz), P(hx, -hy, hz), P(-hx, -hy, hz)]))
        for n, q in faces:
            self.quad(q[0], q[1], q[2], q[3], n)

    def cylinder(self, base, radius, height, seg=8, top_radius=None, caps=True, axis=None):
        """Vertical cylinder (or cone) standing on base. Smooth sides, flat caps."""
        tr = radius if top_radius is None else top_radius
        ring_b, ring_t = [], []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            ca, sa = math.cos(a), math.sin(a)
            ring_b.append(self.vert((base[0] + ca * radius, base[1], base[2] + sa * radius)))
            ring_t.append(self.vert((base[0] + ca * tr, base[1] + height, base[2] + sa * tr)))
        for k in range(seg):
            k2 = (k + 1) % seg
            a = 2 * math.pi * (k + 0.5) / seg
            n = (math.cos(a), 0.0, math.sin(a))
            self.tri_idx(ring_b[k], ring_t[k], ring_t[k2], n)
            self.tri_idx(ring_b[k], ring_t[k2], ring_b[k2], n)
        if caps and tr > 0.001:
            ctr = self.vert((base[0], base[1] + height, base[2]))
            cap = [self.vert((base[0] + math.cos(2 * math.pi * k / seg) * tr, base[1] + height,
                              base[2] + math.sin(2 * math.pi * k / seg) * tr)) for k in range(seg)]
            for k in range(seg):
                self.tri_idx(ctr, cap[k], cap[(k + 1) % seg], (0, 1, 0))

    def strip(self, pts, width, y, closed=False, offset=0.0):
        """Flat ribbon along a polyline of (x, z) points, facing up."""
        n = len(pts)
        left, right = [], []
        for k in range(n):
            if closed:
                p0, p1, p2 = pts[k - 1], pts[k], pts[(k + 1) % n]
            else:
                p0 = pts[max(k - 1, 0)]; p1 = pts[k]; p2 = pts[min(k + 1, n - 1)]
            d0 = norm((p1[0] - p0[0], 0, p1[1] - p0[1])) if p1 != p0 else None
            d1 = norm((p2[0] - p1[0], 0, p2[1] - p1[1])) if p2 != p1 else None
            if d0 is None: d0 = d1
            if d1 is None: d1 = d0
            t = norm(add(d0, d1))
            lx, lz = t[2], -t[0]  # left of travel
            cosm = max(0.35, lx * d1[2] + lz * (-d1[0]))
            hw = width / 2.0 / cosm
            cx, cz = p1[0] + lx * offset / cosm, p1[1] + lz * offset / cosm
            left.append((cx + lx * hw, y, cz + lz * hw))
            right.append((cx - lx * hw, y, cz - lz * hw))
        segs = n if closed else n - 1
        for k in range(segs):
            k2 = (k + 1) % n
            self.quad(left[k], left[k2], right[k2], right[k], (0, 1, 0))

    def extend(self, other):
        base = self.nverts()
        self.v.extend(other.v)
        self.i.extend(x + base for x in other.i)


class MeshSet:
    """One Mesh per material."""

    def __init__(self):
        self.m = {}

    def __getitem__(self, mat):
        if mat not in self.m:
            self.m[mat] = Mesh()
        return self.m[mat]

    def export(self, digits=2):
        out = []
        for mat, mesh in self.m.items():
            if not mesh.i:
                continue
            out.append({"mat": mat, "v": [round(x, digits) for x in mesh.v], "i": mesh.i})
        return out

    def export_chunks(self, tile=200.0, digits=2):
        """Split every material mesh into square tiles (by triangle centre) so engines can cull them.

        Returns [{"name": "x_z", "parts": [{"mat", "v", "i"}]}]."""
        chunks = {}
        for mat, mesh in self.m.items():
            v = mesh.v
            buckets = {}
            for t in range(0, len(mesh.i), 3):
                a, b, c = mesh.i[t], mesh.i[t + 1], mesh.i[t + 2]
                cx = (v[a * 3] + v[b * 3] + v[c * 3]) / 3.0
                cz = (v[a * 3 + 2] + v[b * 3 + 2] + v[c * 3 + 2]) / 3.0
                key = (int(math.floor(cx / tile)), int(math.floor(cz / tile)))
                buckets.setdefault(key, []).append((a, b, c))
            for key, tris in buckets.items():
                remap = {}
                vv, ii = [], []
                for tri in tris:
                    for idx in tri:
                        if idx not in remap:
                            remap[idx] = len(vv) // 3
                            vv.extend(round(x, digits) for x in v[idx * 3:idx * 3 + 3])
                        ii.append(remap[idx])
                chunks.setdefault(key, []).append({"mat": mat, "v": vv, "i": ii})
        return [{"name": "%d_%d" % k, "parts": parts} for k, parts in sorted(chunks.items())]


# --------------------------------------------------------------------------
# materials (shared look; each engine maps these to its own material system)
# --------------------------------------------------------------------------

MATERIALS = []


def material(mid, color, rough=0.8, metal=0.0, emit=None, emit_strength=0.0, two_sided=False):
    MATERIALS.append({
        "id": mid, "color": [round(c, 3) for c in color], "rough": rough, "metal": metal,
        "emit": [round(c, 3) for c in (emit or (0, 0, 0))], "emitStrength": emit_strength,
        "twoSided": two_sided,
    })


material("grass", (0.20, 0.33, 0.12), 0.95)
material("sand", (0.80, 0.70, 0.50), 0.95)
material("asphalt", (0.085, 0.085, 0.095), 0.88)
material("asphalt_ring", (0.075, 0.075, 0.085), 0.82)
material("marking", (0.86, 0.86, 0.82), 0.6)
material("marking_y", (0.92, 0.68, 0.12), 0.6)
material("pavement", (0.46, 0.44, 0.41), 0.92)
material("concrete", (0.58, 0.57, 0.54), 0.9)
material("water", (0.03, 0.16, 0.20), 0.04, 0.2)
material("roof", (0.24, 0.24, 0.26), 0.9)
material("tile_roof", (0.60, 0.24, 0.13), 0.8)
material("glass_tower", (0.16, 0.24, 0.32), 0.08, 0.7)
material("win_lit", (1.0, 0.78, 0.5), 0.3, 0.0, (1.0, 0.70, 0.40), 1.4)
material("win_dark", (0.05, 0.07, 0.09), 0.08, 0.6)
BLDG = [(0.86, 0.80, 0.70), (0.93, 0.66, 0.52), (0.95, 0.85, 0.55), (0.55, 0.74, 0.72),
        (0.88, 0.88, 0.86), (0.72, 0.55, 0.62), (0.60, 0.66, 0.78), (0.78, 0.72, 0.58)]
for k, c in enumerate(BLDG):
    material("bldg_%d" % k, c, 0.85)
material("palm_trunk", (0.38, 0.29, 0.20), 0.95)
material("palm_leaf", (0.16, 0.40, 0.10), 0.85, two_sided=True)
material("tree_leaf", (0.13, 0.32, 0.10), 0.9)
material("metal", (0.55, 0.57, 0.60), 0.35, 0.9)
material("dark_metal", (0.12, 0.12, 0.13), 0.5, 0.7)
material("lamp_glow", (1.0, 0.86, 0.6), 0.3, 0.0, (1.0, 0.78, 0.5), 8.0)
material("wood", (0.42, 0.28, 0.16), 0.9)
material("net", (0.10, 0.09, 0.08), 0.9, two_sided=True)
material("rail", (0.80, 0.80, 0.76), 0.6, 0.3)
CONT = [(0.70, 0.16, 0.10), (0.10, 0.35, 0.60), (0.18, 0.50, 0.25), (0.85, 0.55, 0.10), (0.55, 0.55, 0.58)]
for k, c in enumerate(CONT):
    material("container_%d" % k, c, 0.7, 0.3)
material("crane", (0.90, 0.62, 0.08), 0.6, 0.4)
material("hull", (0.12, 0.14, 0.18), 0.6, 0.2)
material("hull_red", (0.55, 0.10, 0.08), 0.7)
material("event", (1.0, 0.55, 0.15), 0.5, 0.0, (1.0, 0.5, 0.12), 4.0)
material("trap", (0.25, 0.7, 1.0), 0.5, 0.0, (0.25, 0.7, 1.0), 4.0)
material("barrier", (0.85, 0.2, 0.1), 0.6)
material("crate", (0.55, 0.38, 0.20), 0.9)
material("barrel", (0.15, 0.30, 0.55), 0.6, 0.4)
material("cone", (0.95, 0.40, 0.05), 0.7)
# car materials
material("paint", (0.75, 0.08, 0.05), 0.22, 0.55)
material("car_glass", (0.03, 0.04, 0.05), 0.04, 0.6)
material("trim", (0.05, 0.05, 0.055), 0.55, 0.2)
material("chrome", (0.85, 0.85, 0.86), 0.12, 1.0)
material("headlight", (1.0, 0.97, 0.9), 0.2, 0.0, (1.0, 0.95, 0.85), 5.0)
material("taillight", (0.6, 0.02, 0.02), 0.3, 0.0, (1.0, 0.04, 0.02), 1.5)
material("siren_red", (0.6, 0.02, 0.02), 0.3, 0.0, (1.0, 0.05, 0.05), 0.0)
material("siren_blue", (0.02, 0.05, 0.6), 0.3, 0.0, (0.1, 0.25, 1.0), 0.0)
material("tire", (0.035, 0.035, 0.04), 0.92)
material("rim", (0.62, 0.63, 0.66), 0.28, 1.0)
material("stripe", (0.08, 0.16, 0.55), 0.4, 0.3)
material("canopy", (0.06, 0.06, 0.06), 0.85)
material("seat", (0.25, 0.12, 0.08), 0.9)

PAINTS = {  # flat r, g, b lists
    "player": [0.78, 0.07, 0.04],
    "rival": [0.95, 0.75, 0.05, 0.05, 0.35, 0.85, 0.08, 0.08, 0.09, 0.15, 0.65, 0.35],
    "police": [0.92, 0.92, 0.94],
    "traffic": [0.85, 0.85, 0.86, 0.55, 0.56, 0.58, 0.1, 0.1, 0.12, 0.62, 0.12, 0.1,
                0.15, 0.25, 0.5, 0.85, 0.78, 0.6, 0.3, 0.45, 0.35, 0.92, 0.92, 0.9],
}


# --------------------------------------------------------------------------
# polyline helpers
# --------------------------------------------------------------------------

def rounded_rect(x0, z0, x1, z1, r, seg=10):
    """Clockwise (seen from above, north up) loop of (x, z) points: north side heading east first."""
    pts = []
    corners = [  # centre, start angle (math angle in x/z plane where +z is south)
        ((x1 - r, z0 + r), -90),   # NE corner: from north side going to east side
        ((x1 - r, z1 - r), 0),     # SE
        ((x0 + r, z1 - r), 90),    # SW
        ((x0 + r, z0 + r), 180),   # NW
    ]
    for (cx, cz), a0 in corners:
        for k in range(seg + 1):
            a = math.radians(a0 + 90.0 * k / seg)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    return pts


def poly_len(pts, closed):
    n = len(pts)
    segs = n if closed else n - 1
    return sum(math.dist(pts[k], pts[(k + 1) % n]) for k in range(segs))


def resample(pts, step, closed):
    """Evenly spaced points along a polyline."""
    n = len(pts)
    segs = [(pts[k], pts[(k + 1) % n]) for k in range(n if closed else n - 1)]
    total = sum(math.dist(a, b) for a, b in segs)
    count = max(2, int(round(total / step)))
    out = []
    targets = [total * k / count for k in range(count if closed else count + 1)]
    acc = 0.0
    si = 0
    for t in targets:
        while si < len(segs) - 1 and acc + math.dist(*segs[si]) < t:
            acc += math.dist(*segs[si])
            si += 1
        a, b = segs[si]
        L = math.dist(a, b) or 1.0
        u = min(1.0, max(0.0, (t - acc) / L))
        out.append((a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u))
    return out


def offset_poly(pts, d, closed):
    """Offset a polyline to the LEFT of travel by d metres (miter joins)."""
    n = len(pts)
    out = []
    for k in range(n):
        if closed:
            p0, p1, p2 = pts[k - 1], pts[k], pts[(k + 1) % n]
        else:
            p0 = pts[max(k - 1, 0)]; p1 = pts[k]; p2 = pts[min(k + 1, n - 1)]
        d0 = norm((p1[0] - p0[0], 0, p1[1] - p0[1])) if p1 != p0 else None
        d1 = norm((p2[0] - p1[0], 0, p2[1] - p1[1])) if p2 != p1 else None
        if d0 is None: d0 = d1
        if d1 is None: d1 = d0
        t = norm(add(d0, d1))
        lx, lz = t[2], -t[0]
        cosm = max(0.35, lx * d1[2] + lz * (-d1[0]))
        out.append((p1[0] + lx * d / cosm, p1[1] + lz * d / cosm))
    return out


def fillet(pts, radius, closed, seg=5):
    """Round the corners of a polyline."""
    n = len(pts)
    out = []
    for k in range(n):
        if not closed and (k == 0 or k == n - 1):
            out.append(pts[k])
            continue
        p0, p1, p2 = pts[k - 1], pts[k], pts[(k + 1) % n]
        a = norm((p0[0] - p1[0], 0, p0[1] - p1[1]))
        b = norm((p2[0] - p1[0], 0, p2[1] - p1[1]))
        ang = math.acos(max(-1.0, min(1.0, dot(a, b))))
        if ang > math.radians(170):
            out.append(p1)
            continue
        t = min(radius / math.tan(ang / 2), math.dist(p0, p1) * 0.45, math.dist(p1, p2) * 0.45)
        s = (p1[0] + a[0] * t, p1[1] + a[2] * t)
        e = (p1[0] + b[0] * t, p1[1] + b[2] * t)
        for j in range(seg + 1):
            u = j / seg
            # quadratic bezier s -> p1 -> e
            x = (1 - u) ** 2 * s[0] + 2 * (1 - u) * u * p1[0] + u * u * e[0]
            z = (1 - u) ** 2 * s[1] + 2 * (1 - u) * u * p1[1] + u * u * e[1]
            out.append((x, z))
    return out


def flat3(pts, y=0.0, digits=2):
    out = []
    for p in pts:
        out.extend((round(p[0], digits), round(y, digits), round(p[1], digits)))
    return out


# --------------------------------------------------------------------------
# the map
# --------------------------------------------------------------------------

LAND_W, LAND_E, LAND_N, LAND_S = -460.0, 480.0, -500.0, 470.0
CANAL_HALF = 15.0
WATER_Y = -1.2
RING = 380.0
RING_R = 80.0
RING_W = 18.0
AVES = [-250.0, -120.0, 120.0, 250.0]
STREETS = [-250.0, -120.0, 120.0, 250.0]
STREET_W = 11.0
CANAL_RD = 30.0
CANAL_RD_W = 10.0

Y_PAVE = 0.012
Y_ROAD = 0.025
Y_RING = 0.03
Y_MARK = 0.04

world = MeshSet()
colliders = []
lights = []
props = []      # dynamic smashables
roads = []      # (pts, width, closed) for the minimap and the road graph


def collider(c, size, yaw=0.0, pitch=0.0, surf="concrete"):
    colliders.append({"p": [round(c[0], 2), round(c[1], 2), round(c[2], 2)],
                      "s": [round(size[0], 2), round(size[1], 2), round(size[2], 2)],
                      "yaw": round(yaw, 2), "pitch": round(pitch, 2), "surf": surf})


def solid_box(mat, c, size, yaw=0.0, pitch=0.0, surf="concrete", bottom=False):
    world[mat].box(c, size, yaw, pitch, bottom)
    collider(c, size, yaw, pitch, surf)


# ---- land, water, sea floor -------------------------------------------------
LAND_T = 4.0
north_land = ((LAND_W + LAND_E) / 2, -LAND_T / 2, (LAND_N - CANAL_HALF) / 2)
north_size = (LAND_E - LAND_W, LAND_T, -CANAL_HALF - LAND_N)
south_land = ((LAND_W + LAND_E) / 2, -LAND_T / 2, (LAND_S + CANAL_HALF) / 2)
south_size = (LAND_E - LAND_W, LAND_T, LAND_S - CANAL_HALF)
for c, s in ((north_land, north_size), (south_land, south_size)):
    collider(c, s, surf="ground")
    # visible sides only (the top is drawn as grass and sand below)
    world["concrete"].box(c, s, top=False)

# grass top split around the beach strip
BEACH_X = -400.0
for (z0, z1) in ((LAND_N, -CANAL_HALF), (CANAL_HALF, LAND_S)):
    world["grass"].quad((BEACH_X, 0.0, z0), (LAND_E, 0.0, z0), (LAND_E, 0.0, z1), (BEACH_X, 0.0, z1), (0, 1, 0))
    world["sand"].quad((LAND_W, 0.0, z0), (BEACH_X, 0.0, z0), (BEACH_X, 0.0, z1), (LAND_W, 0.0, z1), (0, 1, 0))

# sea floor that catches anything that drives into the water
collider((0, -8.0, 0), (4000, 2, 4000), surf="water")
WATER = {"y": WATER_Y, "size": 6000.0}

# ---- roads -----------------------------------------------------------------
ring_pts = rounded_rect(-RING, -RING, RING, RING, RING_R, seg=12)
world["asphalt_ring"].strip(ring_pts, RING_W, Y_RING, closed=True)
roads.append((ring_pts, RING_W, True, "ring"))

straight_roads = []
for x in AVES:
    straight_roads.append(([(x, -RING), (x, RING)], STREET_W, "ave"))
for z in STREETS:
    straight_roads.append(([(-RING, z), (RING, z)], STREET_W, "street"))
for z in (-CANAL_RD, CANAL_RD):
    straight_roads.append(([(-RING, z), (RING, z)], CANAL_RD_W, "canal"))
# the alley that runs at the canal jump
straight_roads.append(([(0.0, -120.0), (0.0, -CANAL_RD)], 9.0, "alley"))
straight_roads.append(([(0.0, CANAL_RD), (0.0, 120.0)], 9.0, "alley"))
for pts, w, kind in straight_roads:
    world["asphalt"].strip(pts, w, Y_ROAD)
    roads.append((pts, w, False, kind))

# intersection zones (no lane markings inside them)
junctions = []
cross_x = AVES + [-RING, RING]
cross_z = STREETS + [-CANAL_RD, CANAL_RD, -RING, RING]
for x in cross_x:
    for z in cross_z:
        junctions.append((x, z, 10.0 if abs(x) == RING or abs(z) == RING else 7.5))
for z in (-120.0, -CANAL_RD, CANAL_RD, 120.0):
    junctions.append((0.0, z, 7.0))


def in_junction(x, z, pad=0.0):
    for jx, jz, r in junctions:
        if abs(x - jx) < r + pad and abs(z - jz) < r + pad:
            return True
    return False


def dashes(pts, closed, offset, dash, gap, width, mat):
    """Lane marking dashes along a polyline, skipping junctions."""
    line = offset_poly(pts, offset, closed) if offset else pts
    step = dash + gap
    sp = resample(line, 1.0, closed)
    n = len(sp)
    k = 0
    while k + int(dash) < (n if closed else n - 1):
        seg = [sp[(k + j) % n] for j in range(int(dash) + 1)]
        if not any(in_junction(p[0], p[1], 1.5) for p in seg):
            world[mat].strip(seg, width, Y_MARK)
        k += int(step)


# ring: centre double yellow, dashed lane lines, edge lines
for off in (0.2, -0.2):
    line = offset_poly(ring_pts, off, True)
    sp = resample(line, 2.0, True)
    run = []
    for p in sp + [sp[0]]:
        if in_junction(p[0], p[1], 1.0):
            if len(run) > 1:
                world["marking_y"].strip(run, 0.15, Y_MARK)
            run = []
        else:
            run.append(p)
    if len(run) > 1:
        world["marking_y"].strip(run, 0.15, Y_MARK)
for off in (4.5, -4.5):
    dashes(ring_pts, True, off, 4, 8, 0.15, "marking")
for off in (8.5, -8.5):
    world["marking"].strip(offset_poly(ring_pts, off, True), 0.18, Y_MARK, closed=True)
for pts, w, kind in straight_roads:
    if kind == "alley":
        continue
    dashes(pts, False, 0.0, 3, 6, 0.14, "marking")

# ---- city blocks, buildings --------------------------------------------------
xs = [-RING, -250.0, -120.0, 120.0, 250.0, RING]
zs = [-RING, -250.0, -120.0, -CANAL_RD, CANAL_RD, 120.0, 250.0, RING]
road_half = {RING: RING_W / 2, -RING: RING_W / 2}


def half_w_x(x):
    return RING_W / 2 if abs(x) == RING else STREET_W / 2


def half_w_z(z):
    if abs(z) == RING:
        return RING_W / 2
    if abs(z) == CANAL_RD:
        return CANAL_RD_W / 2
    return STREET_W / 2


def inside_ring(x, z, pad):
    """Is (x, z) inside the ring road's inner edge (minus pad)?"""
    lim = RING - RING_W / 2 - pad
    if abs(x) > lim or abs(z) > lim:
        return False
    cx = RING - RING_R
    if abs(x) > cx and abs(z) > cx:
        return math.hypot(abs(x) - cx, abs(z) - cx) < RING_R - RING_W / 2 - pad
    return True


blocks = []
for a in range(len(xs) - 1):
    for b in range(len(zs) - 1):
        z0, z1 = zs[b], zs[b + 1]
        if z0 == -CANAL_RD:  # the canal strip
            continue
        x0, x1 = xs[a], xs[a + 1]
        bx0 = x0 + half_w_x(x0)
        bx1 = x1 - half_w_x(x1)
        bz0 = z0 + half_w_z(z0)
        bz1 = z1 - half_w_z(z1)
        # alley splits the middle blocks next to the canal
        if x0 == -120.0 and x1 == 120.0 and (z1 == -CANAL_RD or z0 == CANAL_RD):
            blocks.append((bx0, bz0, -4.5, bz1))
            blocks.append((4.5, bz0, bx1, bz1))
        else:
            blocks.append((bx0, bz0, bx1, bz1))

PARKS = {(-250.0 + STREET_W / 2, 120.0 + STREET_W / 2), (120.0 + STREET_W / 2, -250.0 + STREET_W / 2)}
park_blocks = []
building_count = 0


def pave_block(x0, z0, x1, z1):
    world["pavement"].quad((x0, Y_PAVE, z0), (x1, Y_PAVE, z0), (x1, Y_PAVE, z1), (x0, Y_PAVE, z1), (0, 1, 0))


def windows(c, w, d, h, floor_h, base_y=0.0):
    """Bands of lit and dark window glass on the four faces of a box building."""
    floors = int((h - 2.0) / floor_h)
    for f in range(floors):
        y0 = base_y + 1.6 + f * floor_h
        y1 = y0 + floor_h * 0.48
        if y1 > base_y + h - 0.8:
            break
        for side in range(4):
            e = 0.04
            # face as origin + run along the facade
            if side == 0:    # north face
                o, run, L, n = (c[0] - w / 2, 0, c[2] - d / 2 - e), (1, 0, 0), w, (0, 0, -1)
            elif side == 1:  # south face
                o, run, L, n = (c[0] - w / 2, 0, c[2] + d / 2 + e), (1, 0, 0), w, (0, 0, 1)
            elif side == 2:  # east face
                o, run, L, n = (c[0] + w / 2 + e, 0, c[2] - d / 2), (0, 0, 1), d, (1, 0, 0)
            else:            # west face
                o, run, L, n = (c[0] - w / 2 - e, 0, c[2] - d / 2), (0, 0, 1), d, (-1, 0, 0)
            # a dark glass band per floor, with a few lit rooms laid over it
            def band(t0, t1, off, mat):
                a0 = (o[0] + run[0] * t0 + n[0] * off, 0, o[2] + run[2] * t0 + n[2] * off)
                a1 = (o[0] + run[0] * t1 + n[0] * off, 0, o[2] + run[2] * t1 + n[2] * off)
                world[mat].quad((a0[0], y0, a0[2]), (a1[0], y0, a1[2]), (a1[0], y1, a1[2]), (a0[0], y1, a0[2]), n)
            band(0.8, L - 0.8, 0.0, "win_dark")
            t = 0.8 + R.uniform(0.0, 6.0)
            while t < L - 3.0:
                seg = min(R.uniform(2.5, 7.0), L - 0.8 - t)
                if R.random() < 0.3:
                    band(t, t + seg, 0.03, "win_lit")
                t += seg + R.uniform(1.0, 6.0)


def pitched_roof(c, w, d, h, mat):
    """Kerala-style tiled gable roof on top of a box (ridge runs along the longer side)."""
    y0 = h
    rh = min(min(w, d) * 0.22, 3.2)
    m = world[mat]
    ov = 0.6
    if w >= d:
        x0, x1 = c[0] - w / 2 - ov, c[0] + w / 2 + ov
        z0, z1 = c[2] - d / 2 - ov, c[2] + d / 2 + ov
        ridge = c[2]
        m.quad((x0, y0, z0), (x1, y0, z0), (x1, y0 + rh, ridge), (x0, y0 + rh, ridge), norm((0, d, -rh * 2)))
        m.quad((x0, y0, z1), (x0, y0 + rh, ridge), (x1, y0 + rh, ridge), (x1, y0, z1), norm((0, d, rh * 2)))
        m.tri((x0, y0, z0), (x0, y0 + rh, ridge), (x0, y0, z1), (-1, 0, 0))
        m.tri((x1, y0, z0), (x1, y0, z1), (x1, y0 + rh, ridge), (1, 0, 0))
    else:
        x0, x1 = c[0] - w / 2 - ov, c[0] + w / 2 + ov
        z0, z1 = c[2] - d / 2 - ov, c[2] + d / 2 + ov
        ridge = c[0]
        m.quad((x0, y0, z0), (x0, y0, z1), (ridge, y0 + rh, z1), (ridge, y0 + rh, z0), norm((-w, rh * 2, 0)))
        m.quad((x1, y0, z0), (ridge, y0 + rh, z0), (ridge, y0 + rh, z1), (x1, y0, z1), norm((w, rh * 2, 0)))
        m.tri((x0, y0, z0), (ridge, y0 + rh, z0), (x1, y0, z0), (0, 0, -1))
        m.tri((x0, y0, z1), (x1, y0, z1), (ridge, y0 + rh, z1), (0, 0, 1))


def building(c, w, d, h, style):
    global building_count
    building_count += 1
    if style == "tower":
        solid_box("glass_tower", (c[0], h / 2, c[2]), (w, h, d))
        windows(c, w, d, h, 3.6)
        world["roof"].box((c[0], h + 0.6, c[2]), (w * 0.6, 1.2, d * 0.6))
        if R.random() < 0.5:  # red aircraft light pole
            world["metal"].cylinder((c[0], h + 1.2, c[2]), 0.15, 6, seg=6)
    elif style == "house":
        solid_box("bldg_%d" % R.randrange(len(BLDG)), (c[0], h / 2, c[2]), (w, h, d))
        windows(c, w, d, h, 3.2)
        pitched_roof(c, w, d, h, "tile_roof")
    else:
        mat = "bldg_%d" % R.randrange(len(BLDG))
        solid_box(mat, (c[0], h / 2, c[2]), (w, h, d))
        windows(c, w, d, h, 3.4)
        world["roof"].box((c[0], h + 0.25, c[2]), (w + 0.3, 0.5, d + 0.3))
        if R.random() < 0.4:
            world["roof"].box((c[0] + R.uniform(-w / 4, w / 4), h + 1.6, c[2] + R.uniform(-d / 4, d / 4)), (3, 2.2, 3))


def split_lots(x0, z0, x1, z1, depth=0):
    w, d = x1 - x0, z1 - z0
    limit = 22 if math.hypot((x0 + x1) / 2, (z0 + z1) / 2) > 260 else 34
    if (w < limit and d < limit) or depth > 6:
        return [(x0, z0, x1, z1)]
    if w >= d:
        s = x0 + w * R.uniform(0.38, 0.62)
        return split_lots(x0, z0, s, z1, depth + 1) + split_lots(s, z0, x1, z1, depth + 1)
    s = z0 + d * R.uniform(0.38, 0.62)
    return split_lots(x0, z0, x1, s, depth + 1) + split_lots(x0, s, x1, z1, depth + 1)


SIDEWALK = 4.5
for (bx0, bz0, bx1, bz1) in blocks:
    pave_block(bx0, bz0, bx1, bz1)
    if (round(bx0, 1), round(bz0, 1)) in {(round(a, 1), round(b, 1)) for a, b in PARKS}:
        park_blocks.append((bx0, bz0, bx1, bz1))
        continue
    for (lx0, lz0, lx1, lz1) in split_lots(bx0 + SIDEWALK, bz0 + SIDEWALK, bx1 - SIDEWALK, bz1 - SIDEWALK):
        inset = 1.5
        lx0 += inset; lz0 += inset; lx1 -= inset; lz1 -= inset
        if lx1 - lx0 < 8 or lz1 - lz0 < 8:
            continue
        cx, cz = (lx0 + lx1) / 2, (lz0 + lz1) / 2
        if not all(inside_ring(px, pz, 2.0) for px in (lx0, lx1) for pz in (lz0, lz1)):
            continue
        dist = math.hypot(cx, cz * 1.2)
        if dist < 190 and R.random() < 0.55:
            style = "tower"
            h = R.uniform(38, 92) * (1.15 - dist / 400)
        elif dist > 270 and R.random() < 0.6 and (lx1 - lx0) < 24 and (lz1 - lz0) < 24:
            style = "house"
            h = R.uniform(5.5, 9.0)
        else:
            style = "block"
            h = R.uniform(9, 26) * (1.25 - dist / 600)
        building((cx, 0, cz), lx1 - lx0, lz1 - lz0, h, style)


# ---- vegetation and street furniture ------------------------------------------

def palm(x, z, h=None, solid=True):
    h = h or R.uniform(7, 12)
    lean = (R.uniform(-1.2, 1.2), R.uniform(-1.2, 1.2))
    segs = 4
    m = world["palm_trunk"]
    for s in range(segs):
        t0, t1 = s / segs, (s + 1) / segs
        b = (x + lean[0] * t0 * t0, h * t0, z + lean[1] * t0 * t0)
        top = (x + lean[0] * t1 * t1, h * t1, z + lean[1] * t1 * t1)
        r0 = 0.28 - 0.08 * t0
        r1 = 0.28 - 0.08 * t1
        # simple tapered cylinder between b and top (vertical approx with offset ring)
        ring_b, ring_t = [], []
        for k in range(6):
            a = 2 * math.pi * k / 6
            ring_b.append(m.vert((b[0] + math.cos(a) * r0, b[1], b[2] + math.sin(a) * r0)))
            ring_t.append(m.vert((top[0] + math.cos(a) * r1, top[1], top[2] + math.sin(a) * r1)))
        for k in range(6):
            k2 = (k + 1) % 6
            a = 2 * math.pi * (k + 0.5) / 6
            n = (math.cos(a), 0, math.sin(a))
            m.tri_idx(ring_b[k], ring_t[k], ring_t[k2], n)
            m.tri_idx(ring_b[k], ring_t[k2], ring_b[k2], n)
    crown = (x + lean[0], h, z + lean[1])
    leaves = world["palm_leaf"]
    nleaf = 8
    rot = R.uniform(0, 360)
    for k in range(nleaf):
        a = math.radians(rot + 360.0 * k / nleaf + R.uniform(-10, 10))
        L = R.uniform(3.6, 4.6)
        dx, dz = math.cos(a), math.sin(a)
        px, pz = -dz, dx
        droop = R.uniform(1.4, 2.4)
        mid = (crown[0] + dx * L * 0.5, crown[1] + 0.5, crown[2] + dz * L * 0.5)
        tip = (crown[0] + dx * L, crown[1] - droop, crown[2] + dz * L)
        wdt = 0.75
        a1 = (mid[0] + px * wdt, mid[1] - 0.1, mid[2] + pz * wdt)
        a2 = (mid[0] - px * wdt, mid[1] - 0.1, mid[2] - pz * wdt)
        n = norm(cross(sub(a1, crown), sub(a2, crown)))
        if n[1] < 0:
            n = mul(n, -1)
        for nn in (n, mul(n, -1)):  # both sides
            leaves.tri(crown, a1, mid, nn)
            leaves.tri(crown, mid, a2, nn)
            leaves.tri(mid, a1, tip, nn)
            leaves.tri(mid, tip, a2, nn)
    if solid:
        collider((x, 1.5, z), (0.6, 3.0, 0.6), surf="palm")


def tree(x, z):
    h = R.uniform(4, 6)
    world["palm_trunk"].cylinder((x, 0, z), 0.25, h * 0.5, seg=6)
    world["tree_leaf"].cylinder((x, h * 0.35, z), R.uniform(1.8, 2.6), h * 0.75, seg=7, top_radius=0.2)
    collider((x, 1.5, z), (0.6, 3.0, 0.6), surf="palm")


def lamp(x, z, facing, real_light):
    """Street lamp: pole plus an arm that reaches over the road (facing = heading to the road)."""
    h = 8.0
    world["dark_metal"].cylinder((x, 0, z), 0.12, h, seg=6)
    dx, dz = hdir(facing)
    world["dark_metal"].box((x + dx * 1.2, h, z + dz * 1.2), (0.12, 0.12, 2.6), facing)
    world["lamp_glow"].box((x + dx * 2.3, h - 0.12, z + dz * 2.3), (0.35, 0.12, 0.7), facing)
    collider((x, 2.0, z), (0.3, 4.0, 0.3), surf="metal")
    if real_light:
        lights.append({"p": [round(x + dx * 2.3, 2), round(h - 0.5, 2), round(z + dz * 2.3, 2)],
                       "c": [1.0, 0.78, 0.5], "range": 26.0, "energy": 1.0})


# lamps along the ring road, both sides
ring_inner = offset_poly(ring_pts, -(RING_W / 2 + 1.5), True)
ring_outer = offset_poly(ring_pts, RING_W / 2 + 1.5, True)
for side, line in (("in", ring_inner), ("out", ring_outer)):
    sp = resample(line, 44.0, True)
    for k, p in enumerate(sp):
        if in_junction(p[0], p[1], 5.0):
            continue
        # face towards the ring centre line
        q = sp[(k + 1) % len(sp)]
        h = heading_of(q[0] - p[0], q[1] - p[1])
        face = h + 90 if side == "out" else h - 90  # the outer line is left of the road, so the road is to its right
        lamp(p[0], p[1], face, real_light=(k % 2 == 0) if side == "in" else (k % 2 == 1))

# lamps along canal promenades + palms, railing along canal edges
for zs_sign in (-1, 1):
    zl = zs_sign * (CANAL_HALF + 2.0)
    for x in range(-360, 361, 30):
        if any(abs(x - a) < 14 for a in AVES) or abs(x) < 10:
            continue
        palm(float(x) + 7.0, zs_sign * (CANAL_HALF + 6.0), solid=True)
        lamp(float(x), zs_sign * (CANAL_RD - CANAL_RD_W / 2 - 1.2), 0 if zs_sign < 0 else 180, real_light=(x % 60 == 0))
    # railing segments between bridges and the jump
    gaps = [(-RING, RING_W / 2 + 3)] + [(a, STREET_W / 2 + 3) for a in AVES] + [(RING, RING_W / 2 + 3), (0.0, 7.0)]
    xs_edges = sorted([LAND_W] + [g[0] - g[1] for g in gaps] + [g[0] + g[1] for g in gaps] + [LAND_E])
    for k in range(0, len(xs_edges) - 1, 2):
        a, b = xs_edges[k], xs_edges[k + 1]
        if b - a < 1:
            continue
        zc = zs_sign * (CANAL_HALF + 0.3)
        solid_box("rail", ((a + b) / 2, 0.5, zc), (b - a, 1.0, 0.25), surf="metal")

# bridges over the canal
for x, w in [(-RING, RING_W + 4)] + [(a, STREET_W + 4) for a in AVES] + [(RING, RING_W + 4)]:
    solid_box("concrete", (x, -0.45, 0.0), (w, 0.9, CANAL_HALF * 2 + 1.0))
    for s in (-1, 1):
        solid_box("rail", (x + s * (w / 2 - 0.2), 0.55, 0.0), (0.35, 1.1, CANAL_HALF * 2 + 1.0), surf="metal")
    # pillars down into the water
    for s in (-1, 1):
        world["concrete"].box((x + s * (w / 2 - 2), -3.0, 0.0), (1.6, 4.5, 1.6))

# canal jump ramps on the alley (x = 0): north side rises to the south, south side rises to the north
JUMP_PITCH = 14.0
JUMP_LEN = 10.6
for sign in (-1, 1):
    yaw = 180.0 if sign < 0 else 0.0           # north ramp faces south (heading 180)
    start_z = sign * (CANAL_RD - CANAL_RD_W / 2)  # z = -25 or 25
    rgt, up, fw = frame(yaw, JUMP_PITCH)
    thick = 1.2
    start = (0.0, 0.0, start_z)
    centre = add(add(start, mul(fw, JUMP_LEN / 2)), mul(up, -thick / 2))
    solid_box("barrier", centre, (8.0, thick, JUMP_LEN), yaw, JUMP_PITCH, surf="ramp")
    # chevrons
    for k in range(3):
        cpos = add(add(start, mul(fw, 2.0 + k * 3.0)), mul(up, 0.02))
        world["marking"].box(cpos, (6.0, 0.04, 0.6), yaw, JUMP_PITCH)

# other jump ramps: (x, z, heading, length, pitch, width)
RAMPS = [
    (-430.0, -200.0, 0.0, 12.0, 11.0, 7.0),    # beach dune, heading north
    (-430.0, 200.0, 180.0, 12.0, 11.0, 7.0),   # beach dune, heading south
    (440.0, -150.0, 0.0, 14.0, 12.0, 8.0),     # container yard
    (183.0, -200.0, 90.0, 10.0, 12.0, 7.0),    # plaza
    (-185.0, 190.0, 270.0, 10.0, 12.0, 7.0),   # park
]
for (x, z, yaw, L, pitch, w) in RAMPS:
    rgt, up, fw = frame(yaw, pitch)
    thick = 1.0
    start = (x, 0.0, z)
    start = (start[0] - fw[0] * L / 2, 0.0, start[2] - fw[2] * L / 2)
    centre = add(add(start, mul(fw, L / 2)), mul(up, -thick / 2))
    solid_box("barrier", centre, (w, thick, L), yaw, pitch, surf="ramp")
    for k in range(3):
        cpos = add(add(start, mul(fw, 1.5 + k * (L - 3) / 2)), mul(up, 0.02))
        world["marking"].box(cpos, (w - 1.5, 0.04, 0.5), yaw, pitch)

# parks: palms, trees
for (x0, z0, x1, z1) in park_blocks:
    world["grass"].quad((x0 + 3, Y_PAVE + 0.01, z0 + 3), (x1 - 3, Y_PAVE + 0.01, z0 + 3),
                        (x1 - 3, Y_PAVE + 0.01, z1 - 3), (x0 + 3, Y_PAVE + 0.01, z1 - 3), (0, 1, 0))
    for _ in range(16):
        x, z = R.uniform(x0 + 8, x1 - 8), R.uniform(z0 + 8, z1 - 8)
        if any(math.hypot(x - rx, z - rz) < 16 for rx, rz, *_ in RAMPS):
            continue
        (palm if R.random() < 0.6 else tree)(x, z)

# promenade + beach: palms, Chinese fishing nets, boats
for z in range(-440, 441, 26):
    if abs(z) < 25:
        continue
    palm(-395.0 + R.uniform(-1.5, 1.5), float(z) + R.uniform(-4, 4))


def fishing_net(x, z, facing):
    """Cantilevered shore net: a platform, a leaning boom and a square net hanging over the sea."""
    dx, dz = hdir(facing)
    px, pz = -dz, dx
    solid_box("wood", (x, 0.6, z), (6, 1.2, 6), facing, surf="wood")
    m = world["wood"]
    base = (x + dx * 2, 1.2, z + dz * 2)
    tip = (x + dx * 16, 9.0, z + dz * 16)
    for s in (-1, 1):
        b = (base[0] + px * s * 1.2, base[1], base[2] + pz * s * 1.2)
        # boom as thin box from b to tip
        mid = ((b[0] + tip[0]) / 2, (b[1] + tip[1]) / 2, (b[2] + tip[2]) / 2)
        L = math.dist(b, tip)
        pitch = math.degrees(math.asin((tip[1] - b[1]) / L))
        m.box(mid, (0.25, 0.25, L), facing, pitch)
    # net: four corner lines down and a square net
    netc = (x + dx * 16, 1.5, z + dz * 16)
    hw = 4.0
    corners = [(netc[0] + dx * a * hw + px * b * hw, netc[1], netc[2] + dz * a * hw + pz * b * hw) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    n = world["net"]
    for cn in corners:
        mid = ((tip[0] + cn[0]) / 2, (tip[1] + cn[1]) / 2, (tip[2] + cn[2]) / 2)
        L = math.dist(tip, cn)
        yaw = heading_of(cn[0] - tip[0], cn[2] - tip[2])
        pitch = math.degrees(math.asin((cn[1] - tip[1]) / L))
        world["dark_metal"].box(mid, (0.05, 0.05, L), yaw, pitch)
    sag = (netc[0], netc[1] - 0.9, netc[2])
    for k in range(4):
        c0, c1 = corners[k], corners[(k + 1) % 4]
        for nn in ((0, 1, 0), (0, -1, 0)):
            n.tri(c0, c1, sag, nn)
    # counterweight stones
    world["concrete"].box((x - dx * 1.5, 1.8, z - dz * 1.5), (1.2, 1.2, 1.2), facing)


for z in (-330.0, -260.0, -110.0, 70.0, 150.0, 310.0):
    fishing_net(LAND_W + 2.0, z, 270.0)


def boat(x, z, yaw, L, mat):
    m = world[mat]
    rgt, up, fw = frame(yaw)
    m.box((x, WATER_Y + 0.3, z), (L * 0.28, 1.2, L), yaw)
    nose = add((x, WATER_Y + 0.9, z), mul(fw, L / 2 + L * 0.12))
    a = add((x, WATER_Y + 0.9, z), add(mul(fw, L / 2), mul(rgt, L * 0.14)))
    b = add((x, WATER_Y + 0.9, z), add(mul(fw, L / 2), mul(rgt, -L * 0.14)))
    m.tri(a, nose, b, (0, 1, 0))
    world["wood"].box(add((x, WATER_Y + 1.4, z), mul(fw, -L * 0.15)), (L * 0.2, 1.0, L * 0.3), yaw)


for k in range(9):
    boat(R.uniform(-760, -520), R.uniform(-400, 400), R.uniform(0, 360), R.uniform(7, 12), R.choice(["hull", "hull_red"]))
for k in range(5):
    boat(R.uniform(-300, 300), R.uniform(540, 700), R.uniform(60, 120), R.uniform(9, 16), R.choice(["hull", "hull_red"]))

# ---- container port (east of the ring) --------------------------------------
for gx in range(400, 471, 14):
    for gz in range(-330, 331, 16):
        if -60 < gz < 60 or abs(gz + 150) < 18:
            continue
        stack = R.randint(1, 4)
        for s in range(stack):
            mat = "container_%d" % R.randrange(len(CONT))
            world[mat].box((gx + 0.0, 1.3 + s * 2.6, gz + 0.0), (2.5, 2.6, 12.0))
        collider((gx + 0.0, stack * 1.3, gz + 0.0), (2.5, stack * 2.6, 12.0), surf="metal")
# gantry cranes on the quay
for cz in (-250.0, 0.0, 240.0):
    for s in (-1, 1):
        solid_box("crane", (474.0, 22.0, cz + s * 8), (1.6, 44.0, 1.6), surf="metal")
        world["crane"].box((474.0 + 28, 44.5, cz + s * 8), (70.0, 1.6, 1.6), 90.0)
    world["crane"].box((474.0, 45.6, cz), (2.4, 2.4, 18.0))
    world["crane"].box((480.0, 38.0, cz), (8.0, 6.0, 8.0))
# cargo ships in the harbour
for (sx, sz, L) in ((560.0, -200.0, 140.0), (585.0, 140.0, 170.0)):
    world["hull"].box((sx, 3.0, sz), (24.0, 12.0, L))
    for k in range(int(L / 14) - 2):
        world["container_%d" % (k % len(CONT))].box((sx, 10.3 + (k % 3) * 2.6, sz - L / 2 + 14 + k * 13), (20.0, 2.6, 12.0))
    world["concrete"].box((sx, 16.0, sz + L / 2 - 14), (20.0, 14.0, 12.0))

# ---- north old town: tile-roof houses and palms; south docks: warehouses ----------
for _ in range(70):
    x, z = R.uniform(-440, 460), R.uniform(-490, -400)
    if R.random() < 0.45:
        w, d = R.uniform(8, 14), R.uniform(8, 12)
        building((x, 0, z), w, d, R.uniform(4.5, 7), "house")
    else:
        palm(x, z)
for k in range(10):
    x = -300 + k * 62 + R.uniform(-6, 6)
    w, d, h = R.uniform(36, 48), R.uniform(22, 30), R.uniform(9, 13)
    solid_box("bldg_%d" % R.randrange(len(BLDG)), (x, h / 2, 440.0), (w, h, d))
    world["roof"].quad((x - w / 2 - 1, h + 0.05, 440 - d / 2 - 1), (x + w / 2 + 1, h + 0.05, 440 - d / 2 - 1),
                       (x + w / 2 + 1, h + 0.05, 440 + d / 2 + 1), (x - w / 2 - 1, h + 0.05, 440 + d / 2 + 1), (0, 1, 0))
    # big roller doors
    world["dark_metal"].quad((x - 6, 0.0, 440 - d / 2 - 0.05), (x + 6, 0.0, 440 - d / 2 - 0.05),
                             (x + 6, 7.0, 440 - d / 2 - 0.05), (x - 6, 7.0, 440 - d / 2 - 0.05), (0, 0, -1))

# boundary: north wall, east quay edge, south quay edge
solid_box("concrete", (10.0, 1.5, LAND_N + 0.5), (LAND_E - LAND_W, 3.0, 1.0))
solid_box("concrete", (LAND_E - 0.5, 0.6, (LAND_N + LAND_S) / 2), (1.0, 1.2, LAND_S - LAND_N))
solid_box("concrete", (10.0, 0.6, LAND_S - 0.5), (LAND_E - LAND_W, 1.2, 1.0))

# distant mainland skyline across the harbour (no collision)
for _ in range(60):
    x = R.uniform(700, 1300)
    z = R.uniform(-900, 900)
    w, d, h = R.uniform(20, 45), R.uniform(20, 45), R.uniform(20, 140)
    mat = "glass_tower" if R.random() < 0.5 else "bldg_%d" % R.randrange(len(BLDG))
    world[mat].box((x, h / 2 - 1, z), (w, h + 2, d))
    windows((x, 0, z), w, d, h, 4.0)
# far islands with palms
for (ix, iz, rr) in ((-150.0, 760.0, 90.0), (250.0, 820.0, 70.0), (-900.0, -100.0, 120.0)):
    world["sand"].cylinder((ix, -2.0, iz), rr, 2.6, seg=14, top_radius=rr * 0.85)
    for _ in range(14):
        a = R.uniform(0, 2 * math.pi)
        d = R.uniform(0, rr * 0.7)
        palm(ix + math.cos(a) * d, iz + math.sin(a) * d, solid=False)

# ---- smashable props (dynamic bodies) -------------------------------------------
SMASH_SPOTS = [(150.0, -220.0), (190.0, -170.0), (-200.0, 160.0), (-430.0, -150.0), (-430.0, 150.0),
               (440.0, -40.0), (0.0, -75.0), (0.0, 75.0), (300.0, 390.0), (-300.0, -390.0)]
for (sx, sz) in SMASH_SPOTS:
    kind = R.choice(["crate", "barrel"])
    for k in range(6):
        props.append({"type": kind, "p": [round(sx + (k % 3) * 1.4 - 1.4, 2), 0.6 + (k // 3) * 1.2, round(sz + (k // 3) * 0.3, 2)],
                      "yaw": round(R.uniform(-15, 15), 1)})
# cone lines along the canal roads
for x in range(-340, 341, 85):
    for k in range(5):
        props.append({"type": "cone", "p": [float(x + k * 2.5), 0.4, -CANAL_RD + 3.8], "yaw": 0.0})

# ---------------------------------------------------------------------------
# paths: traffic lanes (drive on the left), police patrols, race lines
# ---------------------------------------------------------------------------

paths = []


def add_path(name, kind, pts, closed, speed):
    paths.append({"name": name, "kind": kind, "closed": closed, "speed": speed, "pts": flat3(pts, 0.0)})


ring_cw = ring_pts  # clockwise from above: north side heads east
ring_ccw = list(reversed(ring_pts))
add_path("ring_cw_out", "traffic", resample(offset_poly(ring_cw, 6.75, True), 6.0, True), True, 17.0)
add_path("ring_cw_in", "traffic", resample(offset_poly(ring_cw, 2.25, True), 6.0, True), True, 15.0)
add_path("ring_ccw_out", "traffic", resample(offset_poly(ring_ccw, 6.75, True), 6.0, True), True, 17.0)
add_path("ring_ccw_in", "traffic", resample(offset_poly(ring_ccw, 2.25, True), 6.0, True), True, 15.0)


def rect_loop(x0, z0, x1, z1, cw):
    pts = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]  # clockwise from above (north side heads east)
    return pts if cw else list(reversed(pts))


for (x0, z0, x1, z1, lane) in ((-250.0, -250.0, 250.0, 250.0, 2.75), (-120.0, -120.0, 120.0, 120.0, 2.75),
                              (-250.0, -CANAL_RD, 250.0, CANAL_RD, 2.5)):
    for cw in (True, False):
        loop = rect_loop(x0, z0, x1, z1, cw)
        lane_pts = fillet(offset_poly(loop, lane, True), 7.0, True)
        add_path("grid_%d_%d_%s" % (x1, z1, "cw" if cw else "ccw"), "traffic", resample(lane_pts, 5.0, True), True, 11.5)

add_path("patrol_ring", "patrol", resample(offset_poly(ring_ccw, 2.25, True), 8.0, True), True, 22.0)
add_path("patrol_grid", "patrol", resample(fillet(offset_poly(rect_loop(-120.0, -250.0, 120.0, 250.0, True), 2.75, True), 9.0, True), 8.0, True), True, 18.0)

# ---- events ----------------------------------------------------------------
events = []


def make_event(name, kind, line, closed, laps, cp_spacing, width):
    line_rs = resample(line, 4.0, closed)
    cps = []
    L = len(line_rs)
    step = max(1, int(cp_spacing / 4.0))
    idxs = list(range(step, L, step)) if closed else list(range(step, L - 1, step))
    if closed:
        idxs = idxs + [0] if idxs[-1] != 0 else idxs
    else:
        idxs = idxs + [L - 1]
    for k in idxs:
        p = line_rs[k]
        q = line_rs[(k + 1) % L] if (closed or k + 1 < L) else p
        pp = line_rs[k - 1]
        h = heading_of(q[0] - pp[0], q[1] - pp[1])
        cps.append({"p": [round(p[0], 2), 0.0, round(p[1], 2)], "yaw": round(h, 1), "w": width})
    s = line_rs[0]
    s2 = line_rs[1]
    h0 = heading_of(s2[0] - s[0], s2[1] - s[1])
    # starting grid: 2 x 2 behind the start line
    grid = []
    fx, fz = hdir(h0)
    rx, rz = -fz, fx
    for k in range(4):
        row, col = k // 2, k % 2
        off_f = -8.0 - row * 9.0
        off_r = (-3.0 if col == 0 else 3.0)
        grid.append({"p": [round(s[0] + fx * off_f + rx * off_r, 2), 0.0, round(s[1] + fz * off_f + rz * off_r, 2)], "yaw": round(h0, 1)})
    events.append({
        "name": name, "kind": kind, "laps": laps,
        "start": {"p": [round(s[0] + fx * -14.0, 2), 0.0, round(s[1] + fz * -14.0, 2)], "yaw": round(h0, 1)},
        "checkpoints": cps,
        "line": flat3(line_rs),
        "closed": closed,
        "grid": grid,
    })


# Harbour Circuit: the ring road, starting on the south side heading west (clockwise)
south_start = min(range(len(ring_cw)), key=lambda k: math.hypot(ring_cw[k][0] - 0.0, ring_cw[k][1] - RING))
circ = ring_cw[south_start:] + ring_cw[:south_start]
make_event("Harbour Circuit", "circuit", circ, True, 2, 120.0, RING_W + 6)

# Canal Sprint: point to point through the grid
sprint = [(360.0, -CANAL_RD), (-RING, -CANAL_RD), (-RING, 120.0), (-120.0, 120.0), (-120.0, 250.0),
          (250.0, 250.0), (250.0, CANAL_RD), (365.0, CANAL_RD)]
sprint = fillet(sprint, 14.0, False, seg=6)
make_event("Canal Sprint", "sprint", sprint, False, 1, 90.0, 16.0)

traps = [
    {"name": "Canal Mile", "p": [-60.0, 0.0, CANAL_RD], "yaw": 270.0, "w": 12.0},
    {"name": "Harbour Bridge", "p": [RING, 0.0, 0.0], "yaw": 180.0, "w": 20.0},
    {"name": "North Straight", "p": [0.0, 0.0, -RING], "yaw": 90.0, "w": 20.0},
]

# event and trap markers (visual only, engines also pulse them)
for ev in events:
    s = ev["start"]
    world["event"].cylinder((s["p"][0], 0.05, s["p"][2]), 3.2, 0.12, seg=20)
for t in traps:
    rgt, up, fw = frame(t["yaw"])
    for s in (-1, 1):
        base = add((t["p"][0], 0, t["p"][2]), mul(rgt, s * (t["w"] / 2 + 1.0)))
        world["dark_metal"].cylinder(base, 0.15, 6.5, seg=6)
        world["trap"].box(add(base, (0, 6.5, 0)), (0.5, 0.5, 0.5), t["yaw"])
    world["dark_metal"].box((t["p"][0], 6.6, t["p"][2]), (t["w"] + 2.0, 0.25, 0.25), t["yaw"])

# ---- road graph for police pathfinding ------------------------------------------


def seg_intersect(a, b, c, d):
    r = (b[0] - a[0], b[1] - a[1])
    s = (d[0] - c[0], d[1] - c[1])
    den = r[0] * s[1] - r[1] * s[0]
    if abs(den) < 1e-9:
        return None
    t = ((c[0] - a[0]) * s[1] - (c[1] - a[1]) * s[0]) / den
    u = ((c[0] - a[0]) * r[1] - (c[1] - a[1]) * r[0]) / den
    if -1e-6 <= t <= 1 + 1e-6 and -1e-6 <= u <= 1 + 1e-6:
        return (a[0] + r[0] * t, a[1] + r[1] * t)
    return None


graph_lines = []
for pts, w, closed, kind in roads:
    p = list(pts) + ([pts[0]] if closed else [])
    graph_lines.append(p)
# insert intersections into each polyline
expanded = []
for li, line in enumerate(graph_lines):
    out = [line[0]]
    for k in range(len(line) - 1):
        a, b = line[k], line[k + 1]
        hits = []
        for lj, other in enumerate(graph_lines):
            if lj == li:
                continue
            for m in range(len(other) - 1):
                h = seg_intersect(a, b, other[m], other[m + 1])
                if h is not None:
                    hits.append((math.dist(a, h), h))
        for _, h in sorted(hits):
            out.append(h)
        out.append(b)
    expanded.append(out)
nodes = []
edges = set()


def node_id(p):
    for k, q in enumerate(nodes):
        if math.dist(p, q) < 4.0:
            return k
    nodes.append(p)
    return len(nodes) - 1


for line in expanded:
    dense = []
    for k in range(len(line) - 1):
        a, b = line[k], line[k + 1]
        L = math.dist(a, b)
        n = max(1, int(L / 45.0))
        for j in range(n):
            dense.append((a[0] + (b[0] - a[0]) * j / n, a[1] + (b[1] - a[1]) * j / n))
    dense.append(line[-1])
    ids = [node_id(p) for p in dense]
    for k in range(len(ids) - 1):
        if ids[k] != ids[k + 1]:
            edges.add((min(ids[k], ids[k + 1]), max(ids[k], ids[k + 1])))

graph = {"nodes": flat3(nodes), "edges": [x for e in sorted(edges) for x in e]}

# minimap road lines
minimap = [{"w": w, "closed": closed, "pts": flat3(resample(pts, 10.0, closed) if closed else pts)} for pts, w, closed, kind in roads]

# ---------------------------------------------------------------------------
# cars
# ---------------------------------------------------------------------------


def ear_clip(poly):
    """Triangulate a simple 2D polygon. Returns index triples."""
    n = len(poly)
    area = sum(poly[k][0] * poly[(k + 1) % n][1] - poly[(k + 1) % n][0] * poly[k][1] for k in range(n))
    idx = list(range(n)) if area > 0 else list(reversed(range(n)))
    tris = []

    def is_convex(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 1e-9

    def inside(p, a, b, c):
        d1 = (p[0] - b[0]) * (a[1] - b[1]) - (a[0] - b[0]) * (p[1] - b[1])
        d2 = (p[0] - c[0]) * (b[1] - c[1]) - (b[0] - c[0]) * (p[1] - c[1])
        d3 = (p[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (p[1] - a[1])
        neg = d1 < 0 or d2 < 0 or d3 < 0
        pos = d1 > 0 or d2 > 0 or d3 > 0
        return not (neg and pos)

    guard = 0
    while len(idx) > 3 and guard < 10000:
        guard += 1
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = poly[i0], poly[i1], poly[i2]
            if not is_convex(a, b, c):
                continue
            if any(inside(poly[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                continue
            tris.append((i0, i1, i2))
            idx.pop(k)
            break
        else:
            break
    if len(idx) == 3:
        tris.append(tuple(idx))
    return tris


def body_extrude(ms, profile, hw_fn, mat_fn, side_mat):
    """Extrude a side profile across the car.

    profile: list of (f, y) points (f = metres forward of centre), any winding.
    hw_fn(f, y): half width at that point. mat_fn(edge index, f, y) -> material for the skin quad.
    Car frame: x right, y up, forward = -z.
    """
    n = len(profile)
    area = sum(profile[k][0] * profile[(k + 1) % n][1] - profile[(k + 1) % n][0] * profile[k][1] for k in range(n))
    ccw = area > 0
    L = [(-hw_fn(f, y), y, -f) for f, y in profile]
    Rr = [(hw_fn(f, y), y, -f) for f, y in profile]
    for k in range(n):
        k2 = (k + 1) % n
        f0, y0 = profile[k]
        f1, y1 = profile[k2]
        ef, ey = f1 - f0, y1 - y0
        # outward normal in (f, y): rotate edge
        nf, ny = (ey, -ef) if ccw else (-ey, ef)
        nrm = norm((0.0, ny, -nf))
        mat = mat_fn(k, (f0 + f1) / 2, (y0 + y1) / 2)
        ms[mat].quad(L[k], L[k2], Rr[k2], Rr[k], nrm)
    for tri in ear_clip(profile):
        a, b, c = tri
        ms[side_mat].tri(L[a], L[b], L[c], (-1, 0, 0))
        ms[side_mat].tri(Rr[a], Rr[b], Rr[c], (1, 0, 0))


def arch_profile_bottom(f_rear_bumper, f_front_bumper, y_bottom, wheel_f, wheel_r, wheel_y):
    """Bottom edge from rear bumper to front bumper with semicircular wheel arches."""
    pts = []
    ar = wheel_r + 0.07
    for wf in sorted(wheel_f):
        pass
    cur = [(f_rear_bumper, y_bottom)]
    for wf in sorted(wheel_f):
        cur.append((wf - ar, y_bottom))
        for k in range(1, 8):
            a = math.pi - math.pi * k / 8
            cur.append((wf + math.cos(a) * ar, wheel_y + math.sin(a) * ar))
        cur.append((wf + ar, y_bottom))
    cur.append((f_front_bumper, y_bottom))
    return cur


def box_part(ms, mat, c, size):
    ms[mat].box(c, size, 0.0, 0.0, bottom=True)


def lamp_boxes(ms, f, y, x_abs, size, mat):
    for s in (-1, 1):
        box_part(ms, mat, (s * x_abs, y, -f), size)


def make_car(cid, spec):
    ms = MeshSet()
    wr = spec["wheel_r"]
    wf, wb = spec["wheel_front"], spec["wheel_back"]
    wheels_f = [wf, wb] if not spec.get("trike") else [wb]
    bottom = arch_profile_bottom(spec["rear"], spec["front"], spec["bottom_y"], wheels_f, wr, wr)
    if spec.get("trike"):
        bottom = [(spec["rear"], spec["bottom_y"])] + bottom[1:]
    top = spec["upper"]  # from front bumper back to rear bumper (f decreasing)
    lower = bottom + top
    hw = spec["half_w"]
    shoulder = spec.get("shoulder_y", 0.75)

    def hw_low(f, y):
        w = hw
        if spec.get("taper_front"):
            t = max(0.0, (f - spec["taper_front"][0]) / (spec["front"] - spec["taper_front"][0]))
            w = hw - t * spec["taper_front"][1]
        if y > shoulder:
            w -= 0.05
        if y < spec["bottom_y"] + 0.12:
            w -= 0.02
        return w

    def mat_low(k, f, y):
        return "paint"

    body_extrude(ms, lower, hw_low, mat_low, "paint")
    if spec.get("cabin"):
        cab = spec["cabin"]
        cb_lo, cb_hi = spec["cabin_hw"]
        ylo = min(p[1] for p in cab)
        yhi = max(p[1] for p in cab)

        def hw_cab(f, y):
            t = (y - ylo) / max(0.01, yhi - ylo)
            return cb_lo + (cb_hi - cb_lo) * t

        roof_y = spec.get("roof_mat_above", yhi - 0.02)

        def mat_cab(k, f, y):
            return "paint" if y >= roof_y else spec.get("cabin_skin", "car_glass")

        body_extrude(ms, cab, hw_cab, mat_cab, spec.get("cabin_side", "car_glass"))
    for part in spec.get("parts", []):
        box_part(ms, part[0], part[1], part[2])
    out = {
        "id": cid,
        "parts": ms.export(3),
        "wheels": [],
        "collider": {"p": spec["col_p"], "s": spec["col_s"]},
        "mass": spec["mass"],
        "head": [c for p in spec.get("head", []) for c in p],
    }
    wx = spec["track"]
    if spec.get("trike"):
        out["wheels"].append({"p": [0.0, wr, round(-wf, 3)], "r": wr, "w": spec["wheel_w"], "steer": True, "drive": False})
    else:
        for s in (-1, 1):
            out["wheels"].append({"p": [round(s * wx, 3), wr, round(-wf, 3)], "r": wr, "w": spec["wheel_w"], "steer": True, "drive": spec.get("awd", False)})
    for s in (-1, 1):
        out["wheels"].append({"p": [round(s * wx, 3), wr, round(-wb, 3)], "r": wr, "w": spec["wheel_w"], "steer": False, "drive": True})
    return out


COUPE = {
    "front": 2.22, "rear": -2.2, "bottom_y": 0.30, "wheel_r": 0.34, "wheel_w": 0.27,
    "wheel_front": 1.36, "wheel_back": -1.34, "half_w": 0.96, "track": 0.84, "shoulder_y": 0.74,
    "upper": [(2.27, 0.52), (2.18, 0.70), (1.2, 0.80), (0.72, 0.86), (-1.40, 0.90), (-2.05, 0.92), (-2.24, 0.82), (-2.22, 0.40)],
    "cabin": [(0.80, 0.84), (-0.02, 1.22), (-0.78, 1.25), (-1.55, 0.92), (-1.45, 0.86)],
    "cabin_hw": (0.84, 0.66),
    "parts": [
        ("headlight", (-0.62, 0.66, -2.17), (0.42, 0.09, 0.12)), ("headlight", (0.62, 0.66, -2.17), (0.42, 0.09, 0.12)),
        ("taillight", (-0.6, 0.80, 2.22), (0.5, 0.1, 0.06)), ("taillight", (0.6, 0.80, 2.22), (0.5, 0.1, 0.06)),
        ("trim", (0.0, 0.42, -2.25), (1.1, 0.16, 0.06)),
        ("trim", (0.0, 1.0, 1.98), (1.7, 0.05, 0.34)),       # spoiler blade
        ("trim", (-0.6, 0.95, 1.98), (0.06, 0.14, 0.2)), ("trim", (0.6, 0.95, 1.98), (0.06, 0.14, 0.2)),
        ("chrome", (-0.45, 0.36, 2.22), (0.14, 0.1, 0.12)), ("chrome", (0.45, 0.36, 2.22), (0.14, 0.1, 0.12)),
        ("paint", (-0.9, 0.98, -0.5), (0.16, 0.08, 0.16)), ("paint", (0.9, 0.98, -0.5), (0.16, 0.08, 0.16)),
    ],
    "col_p": [0.0, 0.70, 0.0], "col_s": [1.86, 0.80, 4.4], "mass": 1250.0,
    "head": [[-0.62, 0.66, -2.2], [0.62, 0.66, -2.2]],
}
SEDAN = dict(COUPE)
SEDAN.update({
    "front": 2.3, "rear": -2.3, "wheel_front": 1.42, "wheel_back": -1.42, "half_w": 0.95,
    "upper": [(2.35, 0.52), (2.26, 0.72), (1.2, 0.84), (0.85, 0.88), (-1.55, 0.92), (-2.15, 0.94), (-2.32, 0.84), (-2.3, 0.42)],
    "cabin": [(0.95, 0.86), (0.2, 1.35), (-1.05, 1.36), (-1.70, 0.94), (-1.6, 0.88)],
    "cabin_hw": (0.84, 0.70),
    "parts": [
        ("headlight", (-0.62, 0.68, -2.25), (0.42, 0.1, 0.12)), ("headlight", (0.62, 0.68, -2.25), (0.42, 0.1, 0.12)),
        ("taillight", (-0.6, 0.82, 2.32), (0.5, 0.1, 0.06)), ("taillight", (0.6, 0.82, 2.32), (0.5, 0.1, 0.06)),
        ("trim", (0.0, 0.42, -2.33), (1.6, 0.2, 0.08)),  # push bar
        ("stripe", (-0.905, 0.80, 0.0), (0.02, 0.1, 3.4)), ("stripe", (0.905, 0.80, 0.0), (0.02, 0.1, 3.4)),
        ("trim", (0.0, 1.40, -0.4), (1.2, 0.08, 0.3)),
        ("siren_red", (-0.33, 1.48, -0.4), (0.5, 0.12, 0.26)), ("siren_blue", (0.33, 1.48, -0.4), (0.5, 0.12, 0.26)),
    ],
    "col_p": [0.0, 0.72, 0.0], "col_s": [1.86, 0.84, 4.6], "mass": 1450.0,
    "head": [[-0.62, 0.68, -2.3], [0.62, 0.68, -2.3]],
})
HATCH = {
    "front": 1.9, "rear": -1.85, "bottom_y": 0.30, "wheel_r": 0.31, "wheel_w": 0.22,
    "wheel_front": 1.2, "wheel_back": -1.2, "half_w": 0.84, "track": 0.74, "shoulder_y": 0.8,
    "upper": [(1.95, 0.55), (1.85, 0.78), (1.0, 0.92), (0.75, 0.95), (-1.6, 1.0), (-1.9, 0.9), (-1.88, 0.42)],
    "cabin": [(0.85, 0.93), (0.15, 1.45), (-1.45, 1.48), (-1.72, 1.0), (-1.6, 0.95)],
    "cabin_hw": (0.78, 0.66),
    "parts": [
        ("headlight", (-0.55, 0.72, -1.9), (0.34, 0.12, 0.1)), ("headlight", (0.55, 0.72, -1.9), (0.34, 0.12, 0.1)),
        ("taillight", (-0.68, 0.88, 1.86), (0.16, 0.26, 0.06)), ("taillight", (0.68, 0.88, 1.86), (0.16, 0.26, 0.06)),
        ("trim", (0.0, 0.45, -1.93), (1.3, 0.16, 0.06)),
    ],
    "col_p": [0.0, 0.8, 0.0], "col_s": [1.66, 1.0, 3.8], "mass": 1000.0,
    "head": [],
}
AUTO = {
    "front": 1.35, "rear": -1.3, "bottom_y": 0.28, "wheel_r": 0.24, "wheel_w": 0.12,
    "wheel_front": 1.05, "wheel_back": -0.8, "half_w": 0.66, "track": 0.6, "shoulder_y": 0.95, "trike": True,
    "taper_front": (0.3, 0.32),
    "upper": [(1.4, 0.55), (1.38, 1.0), (1.1, 1.05), (0.75, 1.0), (-1.25, 1.0), (-1.32, 0.5)],
    "cabin": [(0.95, 1.0), (0.85, 1.72), (0.6, 1.82), (-1.3, 1.82), (-1.32, 1.0)],
    "cabin_hw": (0.68, 0.68), "cabin_skin": "canopy", "cabin_side": "canopy", "roof_mat_above": 9.0,
    "parts": [
        ("headlight", (0.0, 0.95, -1.42), (0.22, 0.16, 0.08)),
        ("taillight", (-0.5, 0.75, 1.32), (0.12, 0.1, 0.05)), ("taillight", (0.5, 0.75, 1.32), (0.12, 0.1, 0.05)),
        ("seat", (0.0, 1.15, 0.6), (1.2, 0.5, 0.5)),
        ("car_glass", (0.0, 1.45, -0.92), (1.0, 0.6, 0.04)),
    ],
    "col_p": [0.0, 0.95, 0.0], "col_s": [1.3, 1.5, 2.7], "mass": 450.0,
    "head": [],
}
BUS = {
    "front": 5.6, "rear": -5.6, "bottom_y": 0.45, "wheel_r": 0.52, "wheel_w": 0.32,
    "wheel_front": 3.9, "wheel_back": -3.0, "half_w": 1.25, "track": 1.0, "shoulder_y": 9.0,
    "upper": [(5.62, 0.8), (5.62, 1.5), (5.55, 3.0), (5.3, 3.15), (-5.5, 3.15), (-5.62, 3.0), (-5.6, 0.8)],
    "parts": [
        ("car_glass", (0.0, 2.2, -5.62), (2.2, 1.3, 0.06)),
        ("car_glass", (-1.26, 2.25, 0.3), (0.04, 0.95, 9.4)), ("car_glass", (1.26, 2.25, 0.3), (0.04, 0.95, 9.4)),
        ("headlight", (-0.9, 0.95, -5.62), (0.35, 0.18, 0.06)), ("headlight", (0.9, 0.95, -5.62), (0.35, 0.18, 0.06)),
        ("taillight", (-1.0, 1.1, 5.62), (0.2, 0.4, 0.06)), ("taillight", (1.0, 1.1, 5.62), (0.2, 0.4, 0.06)),
        ("stripe", (-1.26, 1.35, 0.0), (0.03, 0.3, 11.0)), ("stripe", (1.26, 1.35, 0.0), (0.03, 0.3, 11.0)),
    ],
    "col_p": [0.0, 1.8, 0.0], "col_s": [2.5, 2.7, 11.2], "mass": 9000.0,
    "head": [],
}
TRUCK = {
    "front": 3.5, "rear": -3.5, "bottom_y": 0.5, "wheel_r": 0.48, "wheel_w": 0.3,
    "wheel_front": 2.6, "wheel_back": -2.2, "half_w": 1.15, "track": 0.95, "shoulder_y": 9.0,
    "upper": [(3.55, 0.9), (3.5, 2.0), (3.3, 2.65), (1.6, 2.65), (1.6, 1.2), (-3.5, 1.2), (-3.52, 0.9)],
    "parts": [
        ("car_glass", (0.0, 2.15, -3.47), (2.0, 0.7, 0.08)),
        ("container_3", (0.0, 2.25, 1.0), (2.4, 2.1, 5.0)),
        ("headlight", (-0.85, 1.1, -3.55), (0.3, 0.2, 0.06)), ("headlight", (0.85, 1.1, -3.55), (0.3, 0.2, 0.06)),
        ("taillight", (-1.0, 1.0, 3.52), (0.2, 0.2, 0.06)), ("taillight", (1.0, 1.0, 3.52), (0.2, 0.2, 0.06)),
    ],
    "col_p": [0.0, 1.8, 0.0], "col_s": [2.4, 2.6, 7.0], "mass": 6000.0,
    "head": [],
}

cars = [
    make_car("coupe", COUPE),
    make_car("police", SEDAN),
    make_car("hatch", HATCH),
    make_car("auto", AUTO),
    make_car("bus", BUS),
    make_car("truck", TRUCK),
]


def wheel_mesh():
    """Unit wheel (radius 1, width 1) rolling about the x axis, rim on both faces."""
    ms = MeshSet()
    seg = 18
    t = ms["tire"]
    ring = []
    for s in (-0.5, 0.5):
        ring.append([t.vert((s, math.cos(2 * math.pi * k / seg), math.sin(2 * math.pi * k / seg))) for k in range(seg)])
    for k in range(seg):
        k2 = (k + 1) % seg
        a = 2 * math.pi * (k + 0.5) / seg
        n = (0.0, math.cos(a), math.sin(a))
        t.tri_idx(ring[0][k], ring[1][k], ring[1][k2], n)
        t.tri_idx(ring[0][k], ring[1][k2], ring[0][k2], n)
    for s in (-1, 1):
        # sidewall ring from r=1 to r=0.66 (tire), then rim disc
        outer = [(s * 0.5, math.cos(2 * math.pi * k / seg), math.sin(2 * math.pi * k / seg)) for k in range(seg)]
        inner = [(s * 0.46, 0.66 * math.cos(2 * math.pi * k / seg), 0.66 * math.sin(2 * math.pi * k / seg)) for k in range(seg)]
        for k in range(seg):
            k2 = (k + 1) % seg
            ms["tire"].quad(outer[k], outer[k2], inner[k2], inner[k], (s, 0, 0))
        hub = (s * 0.5, 0.0, 0.0)
        for k in range(seg):
            k2 = (k + 1) % seg
            ms["rim"].tri(hub, inner[k], inner[k2], (s, 0, 0))
        for k in range(5):
            a = 2 * math.pi * k / 5
            ms["rim"].box((s * 0.48, 0.36 * math.cos(a), 0.36 * math.sin(a)), (0.06, 0.12, 0.62), yaw=0.0, pitch=0.0)
    return ms.export(3)


def prop_meshes():
    out = {}
    for kind, mat, size in (("crate", "crate", (1.2, 1.2, 1.2)), ("barrel", "barrel", (0.9, 1.2, 0.9))):
        ms = MeshSet()
        if kind == "barrel":
            ms[mat].cylinder((0, -0.6, 0), 0.45, 1.2, seg=12)
            ms["dark_metal"].cylinder((0, -0.25, 0), 0.47, 0.08, seg=12, caps=False)
            ms["dark_metal"].cylinder((0, 0.2, 0), 0.47, 0.08, seg=12, caps=False)
        else:
            ms[mat].box((0, 0, 0), size, bottom=True)
            ms["wood"].box((0, 0, -0.62), (1.0, 0.18, 0.04))
        out[kind] = {"parts": ms.export(3), "s": list(size), "mass": 60.0 if kind == "crate" else 90.0}
    ms = MeshSet()
    ms["cone"].cylinder((0, -0.4, 0), 0.25, 0.8, seg=10, top_radius=0.03)
    ms["dark_metal"].box((0, -0.38, 0), (0.6, 0.04, 0.6), bottom=True)
    out["cone"] = {"parts": ms.export(3), "s": [0.5, 0.8, 0.5], "mass": 4.0}
    return [dict(type=k, **v) for k, v in out.items()]


# ---------------------------------------------------------------------------
# tuning: the same handling numbers in every engine
# ---------------------------------------------------------------------------
TUNING = {
    "mass": 1250.0,
    "maxSpeed": 72.0,          # m/s (259 km/h)
    "boostMaxSpeed": 86.0,     # m/s (310 km/h)
    "accel": 13.0,             # m/s^2 near standstill
    "boostAccel": 9.0,         # extra m/s^2 while boosting
    "brake": 26.0,
    "reverseSpeed": 16.0,
    "grip": 9.0,               # 1/s: how fast sideways slide is killed
    "driftGrip": 1.4,
    "yawRateLow": 2.1,         # rad/s steering at low speed
    "latAccel": 21.0,          # m/s^2 cornering limit (sets steering at speed)
    "driftYawRate": 2.2,
    "yawResponse": 7.0,        # 1/s
    "suspensionRest": 0.28,
    "springK": 42000.0,
    "damperC": 3600.0,
    "downforce": 2.2,          # N per (m/s)^2
    "airGravity": 5.0,         # extra m/s^2 while airborne
    "dragQuad": 0.0006,        # 1/m
    "coastDecel": 1.5,         # m/s^2 engine braking off throttle
    "boostDrain": 0.22,        # per second
    "driftFill": 0.16,
    "nearMissFill": 0.12,
    "airFill": 0.12,
    "takedownFill": 0.3,
}

data = {
    "version": 1,
    "name": "Kochi Rush",
    "sun": {"heading": 258.0, "elevation": 9.5, "color": [1.0, 0.72, 0.48], "energy": 1.0},
    "sky": {"top": [0.16, 0.30, 0.55], "horizon": [0.98, 0.62, 0.38], "ground": [0.12, 0.10, 0.09], "fog": [0.85, 0.58, 0.42]},
    "materials": MATERIALS,
    "paints": PAINTS,
    "water": WATER,
    "chunks": world.export_chunks(200.0, 2),
    "colliders": colliders,
    "lights": lights,
    "props": props,
    "propTypes": prop_meshes(),
    "paths": paths,
    "graph": graph,
    "events": events,
    "traps": traps,
    "minimap": minimap,
    "spawn": {"p": [-60.0, 0.0, 380.0], "yaw": 270.0},
    "cars": cars,
    "wheel": wheel_mesh(),
    "tuning": TUNING,
    "bounds": {"minX": LAND_W, "maxX": LAND_E, "minZ": LAND_N, "maxZ": LAND_S},
}

if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    targets = [
        os.path.join(here, "..", "godot", "data", "world.json"),
        os.path.join(here, "..", "unity", "Assets", "KochiRush", "Resources", "world.json"),
        os.path.join(here, "..", "unreal", "Content", "KochiRush", "Data", "world.json"),
    ]
    text = json.dumps(data, separators=(",", ":"))
    for path in targets:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as fh:
            fh.write(text)
    path = os.path.normpath(targets[0])
    parts = [p for c in data["chunks"] for p in c["parts"]]
    tris = sum(len(m["i"]) // 3 for m in parts)
    verts = sum(len(m["v"]) // 3 for m in parts)
    print("wrote %s: %.1f MB, %d chunks, %d parts, %d verts, %d tris, %d colliders, %d lights, %d buildings, %d graph nodes, %d props"
          % (path, os.path.getsize(path) / 1e6, len(data["chunks"]), len(parts), verts, tris, len(colliders), len(lights),
             building_count, len(nodes), len(props)))
