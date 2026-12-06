#!/usr/bin/env python3
"""screensaver_solids.py -- (2.2) the solids of the screen savers that fly like the toasters (src/solids.h): our own, made by maths, after the
idea of XScreenSaver's that look good in 3D (docs/SCREENSAVERS-3D.md). Each scene is screensavers/2/NAME.mesh (meshes.h): its parts fit in a
sphere of one, and its first picture is what their metal reflects (a sphere map, drawn here too).

    python3 tools/screensaver_solids.py            writes them all; then python3 tools/screensavers.py for the index
    python3 tools/screensaver_solids.py gears      only that one
"""
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # also under python3 -I
from scenes_dir import scenes_dir   # (2.8.2) the plugins repository's backgrounds/scenes

OUT = os.path.join(scenes_dir(), "2")
MOST = 60000   # vertices in a file (meshes.h)
BYTES = 512 * 1024   # (2.4) what 2.2 and 2.3 take at most per file (readIndex in screensavers.h; curl took 600 KB): each one under it
PHI = (1 + 5 ** 0.5) / 2


# ---- triangles: a list of (a, b, c) points and their normals ----
class Part:
    def __init__(self, name):
        self.name, self.tris = name, []   # each: three (point, normal)

    def flat(self, a, b, c):
        n = np.cross(np.subtract(b, a), np.subtract(c, a))
        length = np.linalg.norm(n)
        if length < 1e-12:
            return
        n = n / length
        self.tris.append(((a, n), (b, n), (c, n)))

    def quad(self, a, b, c, d):   # a b c d around
        self.flat(a, b, c)
        self.flat(a, c, d)


def smooth(part, keep=1.0):
    """normals by the faces around each point (where the points are the same), but not over edges sharper than keep (its cosine)"""
    sums = {}
    key = lambda p: tuple(round(float(x), 5) + 0.0 for x in p)   # the same for numbers of numpy and of Python
    faces = []
    for t in part.tris:
        a, b, c = (np.array(v[0]) for v in t)
        n = np.cross(b - a, c - a)
        faces.append(n / (np.linalg.norm(n) + 1e-30))
        for v in (a, b, c):
            sums.setdefault(key(v), []).append(n)
    out = []
    for t, f in zip(part.tris, faces):
        tri = []
        for p, _ in t:
            s = np.zeros(3)
            for n in sums[key(p)]:
                u = n / (np.linalg.norm(n) + 1e-30)
                if np.dot(u, f) >= keep - 1e-6 or keep >= 1.0:
                    s += n
            s = s / (np.linalg.norm(s) + 1e-30)
            tri.append((p, s))
        out.append(tuple(tri))
    part.tris = out


def grid(part, at, nu, nv, wrap_u=True, wrap_v=False):
    """a surface at(u, v), u and v from 0 to 1, as a grid of quads; normals smoothed afterwards"""
    pts = [[at(i / nu, j / nv) for j in range(nv + 1)] for i in range(nu + 1)]
    for i in range(nu):
        for j in range(nv):
            a, b, c, d = pts[i][j], pts[i + 1][j], pts[i + 1][j + 1], pts[i][j + 1]
            part.quad(a, b, c, d)


def fit(parts):
    """each part to a sphere of one, around its middle"""
    for p in parts:
        allp = np.array([v[0] for t in p.tris for v in t])
        mid = (allp.max(0) + allp.min(0)) / 2
        r = np.linalg.norm(allp - mid, axis=1).max()
        p.tris = [tuple(((np.array(q) - mid) / r, n) for q, n in t) for t in p.tris]


# ---- gears: spur gears with a hole for the axle, turning on z ----
def gear(name, teeth, hole=0.22, thick=0.24, spokes=0):
    part = Part(name)
    tip, root = 1.0, 1.0 - max(0.09, 1.5 / teeth)   # teeth as deep as they are wide, as a real gear
    hole = hole if not spokes else 0.16
    prof = []   # (angle, radius) going round
    for k in range(teeth):
        a0 = 2 * math.pi * k / teeth
        w = 2 * math.pi / teeth
        for f, r in ((0.00, root), (0.12, root), (0.30, tip), (0.50, tip), (0.68, root), (0.80, root)):
            prof.append((a0 + f * w, r))
        # the bottom between teeth, rounder
        prof.append((a0 + 0.90 * w, root * 0.995))
    z0, z1 = -thick / 2, thick / 2
    rim = root - 0.16   # where the spokes start (if any)
    pts = lambda a, r, z: (r * math.cos(a), r * math.sin(a), z)
    n = len(prof)
    for k in range(n):
        (a, r), (b, s) = prof[k], prof[(k + 1) % n]
        if b < a:
            b += 2 * math.pi
        inner = rim if spokes else hole
        # the faces, front and back
        part.quad(pts(a, inner, z1), pts(a, r, z1), pts(b, s, z1), pts(b, inner, z1))
        part.quad(pts(b, inner, z0), pts(b, s, z0), pts(a, r, z0), pts(a, inner, z0))
        # the teeth's side
        part.quad(pts(a, r, z0), pts(b, s, z0), pts(b, s, z1), pts(a, r, z1))
    segs = 48
    if spokes:
        # the inside of the rim, the hub, and the spokes
        hub, hz = 0.30, thick * 0.75
        for k in range(segs):
            a, b = 2 * math.pi * k / segs, 2 * math.pi * (k + 1) / segs
            part.quad(pts(b, rim, z0), pts(b, rim, z1), pts(a, rim, z1), pts(a, rim, z0))
            part.quad(pts(a, hub, -hz), pts(b, hub, -hz), pts(b, hub, hz), pts(a, hub, hz))
            part.quad(pts(a, hole, hz), pts(a, hub, hz), pts(b, hub, hz), pts(b, hole, hz))
            part.quad(pts(b, hole, -hz), pts(b, hub, -hz), pts(a, hub, -hz), pts(a, hole, -hz))
            part.quad(pts(b, hole, -hz), pts(b, hole, hz), pts(a, hole, hz), pts(a, hole, -hz))
        sw, sz = 0.07, thick * 0.32
        for k in range(spokes):
            a = 2 * math.pi * (k + 0.5) / spokes
            c, s = math.cos(a), math.sin(a)
            along = lambda d, side, z: (d * c - side * s, d * s + side * c, z)
            r0, r1 = hub - 0.02, rim + 0.02
            box = [along(r0, -sw, -sz), along(r1, -sw, -sz), along(r1, sw, -sz), along(r0, sw, -sz),
                   along(r0, -sw, sz), along(r1, -sw, sz), along(r1, sw, sz), along(r0, sw, sz)]
            for q in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)):
                part.quad(*(box[i] for i in q))
    else:
        for k in range(segs):
            a, b = 2 * math.pi * k / segs, 2 * math.pi * (k + 1) / segs
            part.quad(pts(b, hole, z0), pts(b, hole, z1), pts(a, hole, z1), pts(a, hole, z0))
    smooth(part, keep=0.80)
    return part


def gears():
    return [gear("gear9", 9), gear("gear13", 13), gear("gear18", 18, spokes=4), gear("gear24", 24, spokes=5), gear("gear32", 32, spokes=6)]


# ---- superquadrics: shapes between a ball, a box, a star and a ring ----
def spow(x, e):
    return math.copysign(abs(x) ** e, x)


def superellipsoid(name, e1, e2, nu=30, nv=15):
    part = Part(name)

    def at(u, v):
        th, ph = 2 * math.pi * u, math.pi * (v - 0.5)
        cp, sp = spow(math.cos(ph), e1), spow(math.sin(ph), e1)
        return (cp * spow(math.cos(th), e2), cp * spow(math.sin(th), e2), sp)

    grid(part, at, nu, nv)
    smooth(part, keep=0.35)
    return part


def supertoroid(name, e1, e2, hole=0.42, nu=30, nv=13):
    part = Part(name)

    def at(u, v):
        th, ph = 2 * math.pi * u, 2 * math.pi * v
        r = 1 + hole * spow(math.cos(ph), e1)
        return (r * spow(math.cos(th), e2), r * spow(math.sin(th), e2), hole * spow(math.sin(ph), e1))

    grid(part, at, nu, nv)
    smooth(part, keep=0.35)
    return part


def superquadrics():
    return [superellipsoid("cushion", 0.3, 0.3), superellipsoid("barrel", 0.25, 1.0), superellipsoid("lozenge", 1.0, 0.3),
            superellipsoid("star", 2.6, 2.6), superellipsoid("spindle", 2.2, 0.6), supertoroid("squarering", 0.35, 0.35),
            supertoroid("starring", 1.0, 2.4)]


# ---- polyhedra: the regular ones and some of Archimedes', with flat faces ----
def perms(v, signs=True, cyclic=False):
    import itertools
    out = set()
    orders = [(0, 1, 2), (1, 2, 0), (2, 0, 1)] if cyclic else list(itertools.permutations(range(3)))
    for o in orders:
        w = [v[i] for i in o]
        if signs:
            for s in itertools.product((1, -1), repeat=3):
                out.add(tuple(round(w[i] * s[i], 9) for i in range(3)))
        else:
            out.add(tuple(w))
    return list(out)


def hull(name, points):
    """the convex solid on those points: its faces are the planes with all the points on one side"""
    import itertools
    p = np.array(sorted(set(points)), dtype=float)
    p /= np.linalg.norm(p, axis=1).max()
    planes = []
    for i, j, k in itertools.combinations(range(len(p)), 3):
        n = np.cross(p[j] - p[i], p[k] - p[i])
        if np.linalg.norm(n) < 1e-9:
            continue
        n /= np.linalg.norm(n)
        d = np.dot(n, p[i])
        if d < 0:
            n, d = -n, -d
        side = p @ n - d
        if side.max() > 1e-6:
            continue
        if any(np.dot(n, m) > 1 - 1e-6 for m, _ in planes):
            continue
        planes.append((n, d))
    part = Part(name)
    for n, d in planes:
        on = p[np.abs(p @ n - d) < 1e-6]
        mid = on.mean(0)
        a = on[0] - mid
        a /= np.linalg.norm(a)
        b = np.cross(n, a)
        order = sorted(on, key=lambda q: math.atan2(np.dot(q - mid, b), np.dot(q - mid, a)))
        for k in range(len(order)):   # a fan from the middle, so the faces' shine is even
            part.flat(tuple(mid), tuple(order[k]), tuple(order[(k + 1) % len(order)]))
    return part


def polyhedra():
    g = PHI
    cube = perms((1, 1, 1))
    return [
        hull("tetrahedron", [(1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)]),
        hull("cube", cube),
        hull("octahedron", perms((1, 0, 0))),
        hull("dodecahedron", cube + perms((0, 1 / g, g), cyclic=True)),
        hull("icosahedron", perms((0, 1, g), cyclic=True)),
        hull("cuboctahedron", perms((1, 1, 0))),
        hull("icosidodeca", perms((0, 0, g), cyclic=True) + perms((0.5, g / 2, g * g / 2), cyclic=True)),
        hull("truncoctahedron", perms((0, 1, 2))),
        hull("truncicosahedron", perms((0, 1, 3 * g), cyclic=True) + perms((1, 2 + g, 2 * g), cyclic=True) + perms((g, 2, g ** 3), cyclic=True)),
        hull("rhombicubocta", perms((1, 1, 1 + 2 ** 0.5))),
    ]


# ---- spiky balls: a ball with cones going out ----
def directions(n):
    out = []
    for k in range(n):   # spread evenly (Fibonacci's spiral)
        z = 1 - 2 * (k + 0.5) / n
        r = math.sqrt(1 - z * z)
        a = k * math.pi * (3 - 5 ** 0.5)
        out.append(np.array((r * math.cos(a), r * math.sin(a), z)))
    return out


def spiky(name, n, ball=0.5, wide=0.10, sides=10):
    part = Part(name)
    grid(part, lambda u, v: tuple(ball * np.array((math.cos(2 * math.pi * u) * math.cos(math.pi * (v - 0.5)),
                                                    math.sin(2 * math.pi * u) * math.cos(math.pi * (v - 0.5)), math.sin(math.pi * (v - 0.5))))), 40, 20)
    smooth(part, keep=0.5)
    ball_tris = part.tris
    cones = Part(name)
    for d in directions(n):
        a = np.cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0))
        a /= np.linalg.norm(a)
        b = np.cross(d, a)
        base, tip = d * (ball * 0.92), d * 1.0
        ring = [base + wide * (math.cos(2 * math.pi * k / sides) * a + math.sin(2 * math.pi * k / sides) * b) for k in range(sides)]
        slope = wide / np.linalg.norm(tip - base)
        for k in range(sides):
            p, q = ring[k], ring[(k + 1) % sides]
            np_ = lambda r: tuple((r - base) / np.linalg.norm(r - base) + d * slope)
            n_p, n_q = np.array(np_(p)), np.array(np_(q))
            n_p, n_q = n_p / np.linalg.norm(n_p), n_q / np.linalg.norm(n_q)
            n_t = (n_p + n_q) / np.linalg.norm(n_p + n_q)
            cones.tris.append(((tuple(p), n_p), (tuple(q), n_q), (tuple(tip), n_t)))
    part.tris = ball_tris + cones.tris
    return part


def spikyballs():
    return [spiky("urchin", 24, ball=0.52, wide=0.12), spiky("mine", 42, ball=0.55, wide=0.09), spiky("burr", 80, ball=0.62, wide=0.06, sides=8)]


# ---- knots: tubes along closed knots ----
def tube(name, path, steps, radius=0.13, sides=8):
    """a tube along path(t), t from 0 to 1 and back to where it began; the ring turns as little as it can, and what is left of its turn
    is spread along it"""
    part = Part(name)
    c = np.array([path(k / steps) for k in range(steps)])
    c /= np.linalg.norm(c, axis=1).max() + radius * 1.2 * 0   # fit() does the rest
    tan = np.roll(c, -1, 0) - np.roll(c, 1, 0)
    tan /= np.linalg.norm(tan, axis=1)[:, None]
    n = np.cross(tan[0], (0, 0, 1) if abs(tan[0][2]) < 0.9 else (1, 0, 0))
    n /= np.linalg.norm(n)
    normals = [n]
    for k in range(1, steps + 1):
        t = tan[k % steps]
        m = normals[-1] - t * np.dot(normals[-1], t)
        normals.append(m / np.linalg.norm(m))
    # what it turned by the end, to be undone bit by bit
    end, start, t0 = normals[-1], normals[0], tan[0]
    left = math.atan2(np.dot(np.cross(end, start), t0), np.dot(end, start))
    rings = []
    for k in range(steps):
        t, m = tan[k], normals[k]
        b = np.cross(t, m)
        a = left * k / steps
        m2 = m * math.cos(a) + b * math.sin(a)
        b2 = np.cross(t, m2)
        rings.append([(c[k] + radius * (math.cos(2 * math.pi * j / sides) * m2 + math.sin(2 * math.pi * j / sides) * b2),
                       math.cos(2 * math.pi * j / sides) * m2 + math.sin(2 * math.pi * j / sides) * b2) for j in range(sides)])
    for k in range(steps):
        r0, r1 = rings[k], rings[(k + 1) % steps]
        for j in range(sides):
            a, b, cc, d = r0[j], r0[(j + 1) % sides], r1[(j + 1) % sides], r1[j]
            part.tris.append(((tuple(a[0]), a[1]), (tuple(b[0]), b[1]), (tuple(cc[0]), cc[1])))
            part.tris.append(((tuple(a[0]), a[1]), (tuple(cc[0]), cc[1]), (tuple(d[0]), d[1])))
    return part


def torus_knot(p, q):
    def at(t):
        a = 2 * math.pi * t
        r = 2 + math.cos(q * a)
        return (r * math.cos(p * a) / 3, r * math.sin(p * a) / 3, -math.sin(q * a) / 3)
    return at


def figure_eight(t):
    a = 2 * math.pi * t
    return ((2 + math.cos(2 * a)) * math.cos(3 * a) / 3, (2 + math.cos(2 * a)) * math.sin(3 * a) / 3, math.sin(4 * a) / 3)


def knots():
    return [tube("trefoil", torus_knot(2, 3), 60, 0.16), tube("cinquefoil", torus_knot(2, 5), 75, 0.13), tube("knot34", torus_knot(3, 4), 85, 0.12),
            tube("knot35", torus_knot(3, 5), 95, 0.10), tube("figure8", figure_eight, 70, 0.15)]


# ---- what the metal reflects: a room with a bright sky, a horizon and a dark floor, with two lamps ----
def sphere_map(size=128, warm=False):
    img = np.zeros((size, size, 3))
    for y in range(size):
        for x in range(size):
            u, v = (x + 0.5) / size * 2 - 1, 1 - (y + 0.5) / size * 2
            rr = u * u + v * v
            if rr > 1:
                rr = 1
            # the direction that this point of the ball reflects (as mesh.frag reads it)
            z = 1 - 2 * rr
            s = 2 * math.sqrt(max(0.0, 1 - rr))
            d = np.array((u * s, v * s, z))
            up = d[1]
            sky = np.array((0.62, 0.72, 0.90)) * (0.75 + 0.25 * up) if up > 0 else np.array((0.66, 0.60, 0.54)) * (1 + up * 0.30)
            horizon = math.exp(-(up * 7.0) ** 2)
            c = sky + horizon * np.array((0.95, 0.88, 0.80)) * 0.55
            for lamp, power in ((np.array((-0.45, 0.80, 0.40)), 1.4), (np.array((0.70, 0.35, -0.60)), 0.8)):
                lamp = lamp / np.linalg.norm(lamp)
                c = c + power * max(0.0, np.dot(d, lamp)) ** 40
            if warm:
                c = c * np.array((1.05, 0.98, 0.88))
            img[y, x] = np.clip(c, 0, 1)
    return (img * 255 + 0.5).astype(np.uint8)


NOTICE = """%s -- solids made by maths for SpatialHub (tools/screensaver_solids.py), after the idea of XScreenSaver's «%s» (%s).
None of its code, models or pictures are used: the shapes are our own, and free under the same terms as the rest of SpatialHub.
"""

SCENES = {
    "gears": (gears, "gears", "Jamie Zawinski, after Brian Paul's glxgears", True),
    "superquadrics": (superquadrics, "superquadrics", "Ed Mackey", False),
    "polyhedra": (polyhedra, "polyhedra", "Jamie Zawinski", False),
    "spikyballs": (spikyballs, "dangerball", "Jamie Zawinski", False),
    "knots": (knots, "glknots", "Jamie Zawinski", False),
}


def write(name):
    make, original, authors, warm = SCENES[name]
    parts = make()
    fit(parts)
    verts, table = [], []
    for p in parts:
        first = len(verts) // 6
        for t in p.tris:
            for q, n in t:
                verts += [float(q[0]), float(q[1]), float(q[2]), float(n[0]), float(n[1]), float(n[2])]
        table.append((p.name, first, len(verts) // 6 - first))
    count = len(verts) // 6
    assert count <= MOST and len(parts) <= 64, (name, count)
    out = b"SHMESH1\n" + (NOTICE % (name, original, authors)).encode() + b"\0"
    out += struct.pack("<I", len(table))
    for pname, first, n in table:
        out += pname.encode()[:15].ljust(16, b"\0") + struct.pack("<II", first, n)
    out += struct.pack("<I", count) + struct.pack("<%df" % len(verts), *verts)
    pic = sphere_map(warm=warm)
    out += struct.pack("<I", 1) + struct.pack("<II", pic.shape[1], pic.shape[0]) + pic.tobytes()
    assert len(out) < BYTES, (name, len(out), "too big for 2.2 and 2.3")
    open(os.path.join(OUT, name + ".mesh"), "wb").write(out)
    print("%s.mesh: %d parts, %d vertices, %d KB" % (name, len(table), count, len(out) // 1024))


def main():
    for name in sys.argv[1:] or SCENES:
        write(name)
    return 0


sys.exit(main())
