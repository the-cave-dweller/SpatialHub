#!/usr/bin/env python3
"""screensaver_retro_toasters.py -- (2.0) draws the retro toasters (screensavers/retro.frag) and writes them into it: our own toaster with
wings and our own slice of toast, modelled here with distances, seen from above and in front, and painted as pixel art with a palette of
sixteen. Rodolfo: «dibuja otro parecido, pero no como la cosa de caricatura rara que hiciste», «haz rojo lo marron, y plateado de arriba»,
«define mejor la pastilla y los 2 hoyos», «te falta el pan», «que no todos los tostadores tengan pan en los slot (...) y que varie el slot»,
«panes en angulos se ve bien, añade unos mas visibles, casi en plano», and of the shine on its red front: «debe ser un poco mas rojo».
Nothing of it is taken from another drawing: only the idea, a toaster with wings, is the old one.

The toaster goes in layers, so that each one may have bread in no slot, in one or in both: the body with its far wing (4 frames), the slice
in the near slot and the one in the far slot, and the near wing (4 frames). The toast, in 8 tilts, from nearly on its edge to nearly facing
the eye. Each layer is kept as its box and its pixels, four bits each.

    python3 -I tools/screensaver_retro_toasters.py                  writes them into screensavers/retro.frag (then tools/screensavers.py)
    python3 -I tools/screensaver_retro_toasters.py -n               only says whether what is there is what it draws
    python3 -I tools/screensaver_retro_toasters.py --sheet F.png    and leaves them in a picture, big
"""
import os
import sys

import numpy as np
from PIL import Image

SS = 4  # samples per side of each pixel


def norm(v):
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def rot_x(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def rot_y(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def rot_z(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def round_box(p, b, r):
    q = np.abs(p) - (np.array(b) - r)
    return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(np.max(q, axis=-1), 0) - r


def capsule2(p, a, b, r):
    pa, ba = p - a, b - a
    h = np.clip((pa @ ba) / (ba @ ba), 0, 1)
    return np.linalg.norm(pa - h[..., None] * ba, axis=-1) - r


def slice_sdf(x, y, z, a, b, t, ring=0.045):
    """a slice of bread: x along it, y up, z its thickness. The distance, and whether the face (the crumb) is the nearest"""
    box = np.maximum(np.abs(x) - a, np.abs(y + b * 0.25) - b * 0.75)
    r = a * 0.56
    top = np.minimum(np.hypot(x - a * 0.46, y - b * 0.42) - r, np.hypot(x + a * 0.46, y - b * 0.42) - r)
    flat = np.minimum(box, top)
    side = np.abs(z) - t
    return np.maximum(flat, side), (side > flat) & (flat < -ring)   # the face, inside its ring of crust


# ---------------- the toaster: body space, x along it (its front, where it flies, is -x), y up, z towards the eye ----------------
L, H, W = 0.46, 0.33, 0.235
SLOTS = (0.088, -0.088)          # near, far
DIVE = -0.24                     # nose down: it flies to the left and down
WING = dict(scale=1.05, feathers=6, spread=(0.10, 1.35), length=(0.22, 0.36), radius=(0.064, 0.052))
FLAPS = (1.30, 0.80, 0.25, -0.30)

# materials
CHROME, SLOT, BASE, LEVER, NEAR_WING, FAR_WING, CRUST, CRUMB, TOAST_CRUST, TOAST_CRUMB = range(1, 11)


def wing_sdf(p, flap, side):
    """the wing hangs from a hinge along x, high on the side `side` (+1 near, -1 far), and turns up by `flap`"""
    hinge = np.array([0.02, H - 0.12, side * (W - 0.02)])
    q = p - hinge
    q[..., 2] *= side
    q = q @ rot_x(-flap)
    q = q / WING["scale"]
    u, v, w = q[..., 2], q[..., 0], q[..., 1]   # span outwards, chord backwards (+x), thickness
    uv = np.stack([u, v], -1)
    d = capsule2(uv, np.array([0.0, 0.0]), np.array([0.36, 0.02]), 0.06)   # the leading edge, with its coverts
    fid = np.zeros(u.shape, int)
    n = WING["feathers"]
    for i in range(n):
        k = i / (n - 1.0)
        root = np.array([0.03 + 0.30 * k, 0.04 + 0.02 * k])
        th = WING["spread"][0] + (WING["spread"][1] - WING["spread"][0]) * k
        ln = WING["length"][0] + (WING["length"][1] - WING["length"][0]) * k
        tip = root + ln * np.array([np.sin(th), np.cos(th)])
        di = capsule2(uv, root, tip, WING["radius"][0] + (WING["radius"][1] - WING["radius"][0]) * k)
        fid[di < d] = i + 1
        d = np.minimum(d, di)
    d = np.maximum(d, np.abs(w + 0.10 * u * u) - 0.016)
    return d * WING["scale"], fid


def toaster(p, flap, parts):
    """distance, material and feather of what is in `parts`: body, far, near (the wings), bread0 (near slot), bread1 (far slot)"""
    p = p @ rot_z(DIVE)
    big = np.full(p.shape[:-1], 9.0)
    ds, ms, fs = [], [], []

    def add(d, m, f=None):
        ds.append(d), ms.append(m), fs.append(np.zeros(d.shape, int) if f is None else f)

    if "body" in parts:
        b = p.copy()
        b[..., 2] = b[..., 2] / (1.0 - 0.20 * np.clip(b[..., 1] / H, -1, 1) ** 2)   # its sides bulge, so the chrome has a horizon
        body = round_box(b, (L, H, W), 0.10) * 0.85
        slot = np.minimum.reduce([round_box(p - np.array([0.01, H, z]), (L - 0.09, 0.12, 0.048), 0.03) for z in SLOTS])
        inside = -slot > body                     # carved by a slot: its walls and its floor
        body = np.maximum(body, -slot)
        add(body, np.where(inside, SLOT, CHROME))
        base = round_box(p - np.array([0, -H + 0.01, 0]), (L + 0.01, 0.03, W + 0.005), 0.03)
        feet = np.minimum.reduce([round_box(p - np.array([sx * (L - 0.08), -H - 0.03, sz * (W - 0.06)]), (0.035, 0.03, 0.035), 0.02)
                                  for sx in (-1, 1) for sz in (-1, 1)])
        add(np.minimum(base, feet), np.full(big.shape, BASE))
        track = round_box(p - np.array([-L - 0.005, -0.02, 0.0]), (0.02, 0.17, 0.022), 0.012)   # on its front end, the lever's track
        lever = round_box(p - np.array([-L - 0.09, 0.06, 0.0]), (0.095, 0.028, 0.075), 0.024)  # and its tab
        dial = round_box(p - np.array([L - 0.15, -0.12, W + 0.005]), (0.036, 0.036, 0.03), 0.034)
        add(np.minimum.reduce([track, lever, dial]), np.full(big.shape, LEVER))
    if "far" in parts:
        d, f = wing_sdf(p, flap * 0.85 + 0.15, -1)
        add(d, np.full(big.shape, FAR_WING), f)
    if "near" in parts:
        d, f = wing_sdf(p, flap, +1)
        add(d, np.full(big.shape, NEAR_WING), f)
    for k, z in enumerate(SLOTS):
        if "bread%d" % k in parts:
            d, face = slice_sdf(p[..., 0] - 0.01, p[..., 1] - H - 0.01, p[..., 2] - z, 0.30, 0.16, 0.028)
            add(d, np.where(face, CRUMB, CRUST))
    stack = np.stack(ds, -1)
    k = np.argmin(stack, -1)
    pick = lambda a: np.take_along_axis(np.stack(a, -1), k[..., None], -1)[..., 0]
    return np.min(stack, -1), pick(ms), pick(fs)


TOAST_EYE = (-0.55, 0.80, 1.0, (0.0, 0.0))
TOAST_TILTS = np.radians([80, 70, 60, 50, 40, 30, 20, 10])   # from nearly on its edge to nearly facing the eye


def toast(p, tilt, roll=-0.45):
    """a slice of toast, put as the eye sees it: its face turned `tilt` away from the eye, about the eye's level line"""
    R = rot_y(TOAST_EYE[0]) @ rot_x(-TOAST_EYE[1])
    q = p @ R                                   # the eye's space: x to the right, y up, z towards the eye
    q = q @ rot_z(roll).T @ rot_x(tilt).T
    d, face = slice_sdf(q[..., 0], q[..., 1], q[..., 2], 0.34, 0.34, 0.045, ring=0.026)   # a thin crust: «raya demasiado marcada»
    return d, np.where(face, TOAST_CRUMB, TOAST_CRUST), np.zeros(d.shape, int)


# ---------------- the eye: orthographic, from above, in front and to the left ----------------
def camera(n, yaw, pitch, span, shift):
    s = n * SS
    xs = (np.arange(s) + 0.5) / s - 0.5
    X, Y = np.meshgrid(xs * span + shift[0], -xs * span + shift[1])
    R = rot_y(yaw) @ rot_x(-pitch)
    right, up, fwd = R @ np.array([1, 0, 0.]), R @ np.array([0, 1, 0.]), R @ np.array([0, 0, -1.])
    return (X[..., None] * right + Y[..., None] * up - fwd * 3.0).reshape(-1, 3), fwd


def march(scene, orig, fwd, steps=200):
    t = np.zeros(len(orig))
    hit = np.zeros(len(orig), bool)
    alive = np.ones(len(orig), bool)
    for _ in range(steps):
        idx = np.nonzero(alive)[0]
        if len(idx) == 0:
            break
        d = scene(orig[idx] + t[idx, None] * fwd)[0]
        done = d < 0.0015
        hit[idx[done]] = True
        alive[idx[done]] = False
        t[idx] += np.maximum(d, 0.002) * 0.85
        alive[idx[t[idx] > 6.0]] = False
    return hit, orig + t[:, None] * fwd


def normals(scene, p):
    n = np.zeros_like(p)
    for k in range(3):
        e = np.zeros(3)
        e[k] = 0.002
        n[:, k] = scene(p + e)[0] - scene(p - e)[0]
    return norm(n)


SKY_TOP, SKY_LOW, HORIZON = np.array([0.74, 0.76, 0.81]), np.array([0.93, 0.94, 0.96]), np.array([1.0, 1.0, 1.0])
GROUND_NEAR, GROUND_FAR = np.array([0.30, 0.05, 0.07]), np.array([0.86, 0.26, 0.20])   # red below: its lower half
LIGHT = norm(np.array([-0.5, 0.8, 0.6]))


GLOW = np.array([0.96, 0.62, 0.52])   # the horizon, as the red lower half takes it: a reddish shine, not a white stain


def environment(r):
    y = r[:, 1:2] + 0.42          # the horizon, a little below
    sky = SKY_LOW + (SKY_TOP - SKY_LOW) * np.clip(y * 1.4, 0, 1)
    sky = GLOW + (sky - GLOW) * np.clip((y - 0.04) * 6.0, 0, 1)
    ground = GROUND_FAR + (GROUND_NEAR - GROUND_FAR) * np.clip(-y * 3.0, 0, 1)
    c = np.where(y > 0, sky, ground)
    return np.where(np.abs(y - 0.02) < 0.05, GLOW, c)


def shade(p, n, fwd, m):
    col = np.zeros((len(p), 3))
    r = fwd - 2 * (n @ fwd)[:, None] * n
    spec = np.clip(r @ LIGHT, 0, 1) ** 40
    lam = np.clip(n @ LIGHT, 0, 1)[:, None]
    put = lambda which, c: col.__setitem__(m == which, c[m == which] if np.ndim(c) == 2 else c)
    put(CHROME, environment(r) * 0.92 + spec[:, None] * 1.2)
    put(SLOT, np.array([0.06, 0.05, 0.07]))
    dark = np.array([0.08, 0.07, 0.09]) + 0.25 * lam + 0.9 * spec[:, None]
    put(BASE, np.where(n[:, 1:2] > 0.5, np.array([0.10, 0.10, 0.12]) + 0.46 * lam, dark) + 0.9 * spec[:, None])   # the base: its upper edge shines
    put(LEVER, dark)
    feather = np.array([0.66, 0.68, 0.76]) + 0.36 * lam
    put(NEAR_WING, feather)
    put(FAR_WING, feather * 0.86)
    put(CRUST, np.array([0.40, 0.19, 0.07]) + 0.30 * lam * np.array([1, 0.7, 0.4]))
    put(CRUMB, np.array([0.70, 0.45, 0.18]) + 0.30 * lam * np.array([1, 0.85, 0.55]))
    put(TOAST_CRUST, np.array([0.50, 0.26, 0.09]) + 0.32 * lam * np.array([1, 0.7, 0.4]))
    put(TOAST_CRUMB, np.array([0.66, 0.42, 0.16]) + 0.36 * lam * np.array([1, 0.86, 0.6]))
    return np.clip(col, 0, 1)


def render(scene, n, eye):
    orig, fwd = camera(n, *eye)
    hit, p = march(scene, orig, fwd)
    m, f, col = np.zeros(len(p), int), np.zeros(len(p), int), np.zeros((len(p), 3))
    if hit.any():
        ph = p[hit]
        _, m[hit], f[hit] = scene(ph)
        col[hit] = shade(ph, normals(scene, ph), fwd, m[hit])
    s = n * SS
    return hit.reshape(s, s), col.reshape(s, s, 3), m.reshape(s, s), f.reshape(s, s)


BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.5
DITHERED = (CHROME, CRUMB, TOAST_CRUMB)


def pixelate(r, n, palette, keep, outline=1, white=None, use=None):
    """one pixel out of each SS x SS samples, only of the materials in `keep`: covered by more than half of them, its colour the mean, then
    the nearest of the palette (with a little order dither on what shines). Lines between feathers, a light far rim over each slot, an outline"""
    hit, col, m, f = r
    mine = hit & np.isin(m, keep)
    cover = mine.reshape(n, SS, n, SS).mean((1, 3))
    cnt = np.maximum(mine.reshape(n, SS, n, SS).sum((1, 3)), 1)
    c = (col * mine[..., None]).reshape(n, SS, n, SS, 3).sum((1, 3)) / cnt[..., None]
    key = np.where(mine, m * 16 + f, 0).reshape(n, SS, n, SS).transpose(0, 2, 1, 3).reshape(n, n, SS * SS)
    allkey = np.where(hit, m * 16 + f, 0).reshape(n, SS, n, SS).transpose(0, 2, 1, 3).reshape(n, n, SS * SS)

    def majority(k):
        out = np.zeros((n, n), int)
        for y in range(n):
            for x in range(n):
                v = k[y, x][k[y, x] > 0]
                if len(v):
                    vals, cn = np.unique(v, return_counts=True)
                    out[y, x] = vals[np.argmax(cn)]
        return out

    maj, seen = majority(key), majority(allkey)
    pal = np.array(palette[1:], float) / 255.0
    idx = np.zeros((n, n), int)
    for y in range(n):
        for x in range(n):
            if cover[y, x] >= 0.5:
                cc = c[y, x] + (BAYER[y % 4, x % 4] * (0.05 if maj[y, x] // 16 == TOAST_CRUMB else 0.08) if maj[y, x] // 16 in DITHERED else 0)
                allowed = np.array(use.get(maj[y, x] // 16, range(1, len(palette)))) if use else np.arange(1, len(palette))
                idx[y, x] = int(allowed[np.argmin(((pal[allowed - 1] - cc) ** 2).sum(1))])
    out = idx.copy()
    darker = lambda i: 1 + int(np.argmin(((pal - pal[i - 1] * 0.72) ** 2).sum(1)))
    for y in range(n):
        for x in range(n):
            k = maj[y, x]
            if idx[y, x] == 0:
                if any(0 <= y + dy < n and 0 <= x + dx < n and idx[y + dy, x + dx] for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0))):
                    out[y, x] = outline
                continue
            if k // 16 in (NEAR_WING, FAR_WING):
                for dy, dx in ((-1, 0), (0, 1)):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < n and 0 <= xx < n and maj[yy, xx] // 16 == k // 16 and maj[yy, xx] != k and maj[yy, xx] % 16 < k % 16:
                        out[y, x] = darker(idx[y, x])
            if k // 16 == FAR_WING and any(0 <= y + dy < n and 0 <= x + dx < n and maj[y + dy, x + dx] // 16 in (CHROME, SLOT, BASE, LEVER)
                                           for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0))):
                out[y, x] = outline          # the far wing, cut out against the body
            if white and k // 16 == CHROME and y + 1 < n and seen[y + 1, x] // 16 == SLOT:
                out[y, x] = white
    return out


TOASTER_PAL = [(0, 0, 0), (16, 14, 22), (44, 40, 52), (110, 52, 20), (78, 16, 22), (128, 26, 30), (178, 40, 38), (222, 84, 64),
               (246, 170, 150), (112, 116, 128), (156, 160, 172), (198, 202, 212), (230, 232, 238), (255, 255, 255), (200, 130, 54), (236, 184, 100)]
TOASTER_USE = {CHROME: (2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13), SLOT: (1, 2), BASE: (1, 2, 9, 10), LEVER: (1, 2, 9, 10),
               NEAR_WING: (9, 10, 11, 12, 13), FAR_WING: (9, 10, 11, 12, 13), CRUST: (3, 14), CRUMB: (3, 14, 15)}
TOAST_PAL = [(0, 0, 0), (16, 14, 22), (70, 32, 12), (104, 50, 18), (138, 72, 28), (170, 98, 38), (196, 124, 50), (216, 150, 66),
             (232, 176, 88), (244, 200, 116), (250, 222, 150), (255, 240, 190), (90, 44, 16), (152, 84, 32), (226, 162, 76), (40, 22, 12)]
EYE = (-0.55, 0.80, 1.72, (0.10, 0.20))
N = 64


def toaster_layers():
    """back[frame] (the body and its far wing), bread0 and bread1 (out of the near and the far slot), near[frame]"""
    back, near = [], []
    for fl in FLAPS:
        back.append(pixelate(render(lambda p, fl=fl: toaster(p, fl, {"body", "far"}), N, EYE), N, TOASTER_PAL,
                             (CHROME, SLOT, BASE, LEVER, FAR_WING), white=13, use=TOASTER_USE))
        near.append(pixelate(render(lambda p, fl=fl: toaster(p, fl, {"body", "near"}), N, EYE), N, TOASTER_PAL, (NEAR_WING,), use=TOASTER_USE))
    bread = [pixelate(render(lambda p, k=k: toaster(p, 0.0, {"body", "bread%d" % k}), N, EYE), N, TOASTER_PAL, (CRUST, CRUMB), use=TOASTER_USE) for k in (0, 1)]
    return back, bread, near


def toast_frames(n=40):
    return [pixelate(render(lambda p, t=t: toast(p, t), n, TOAST_EYE), n, TOAST_PAL, (TOAST_CRUST, TOAST_CRUMB)) for t in TOAST_TILTS]


def over(*layers):
    out = layers[0].copy()
    for l in layers[1:]:
        out = np.where(l > 0, l, out)
    return out


def sheet(frames, palette, scale=5):
    n = frames[0].shape[0]
    im = Image.new("RGBA", (len(frames) * (n * scale + 8), n * scale), (24, 26, 40, 255))
    pal = np.array(palette, np.uint8)
    for k, fr in enumerate(frames):
        rgba = np.zeros((n, n, 4), np.uint8)
        rgba[..., :3] = pal[fr]
        rgba[..., 3] = np.where(fr > 0, 255, 0)
        sp = Image.fromarray(rgba).resize((n * scale, n * scale), Image.NEAREST)
        im.paste(sp, (k * (n * scale + 8), 0), sp)
    return im


sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # also under python3 -I
from scenes_dir import scenes_dir   # (2.8.2) the plugins repository's backgrounds/scenes

FRAG = os.path.join(scenes_dir(), "retro.frag")
BEGIN = "/* ---- the drawings: written by tools/screensaver_retro_toasters.py, not by hand ---- */\n"
END = "/* ---- until here ---- */\n"


def block(sprites):
    """the GLSL of the drawings: the two palettes, each layer's box (in its frame) and where its pixels begin, and the pixels, eight in a word"""
    boxes, at, pix = [], [], []
    for sp in sprites:
        ys, xs = np.nonzero(sp)
        if len(xs) == 0:
            boxes.append((0, 0, 0, 0)), at.append(len(pix))
            continue
        x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
        boxes.append((int(x0), int(y0), int(x1 - x0), int(y1 - y0))), at.append(len(pix))
        pix += [int(v) for v in sp[y0:y1, x0:x1].reshape(-1)]
    pix += [0] * (-len(pix) % 8)
    words = [sum(pix[k + j] << (4 * j) for j in range(8)) for k in range(0, len(pix), 8)]
    pal = lambda name, p: "const vec3 %s[16] = vec3[](%s);\n" % (name, ", ".join("vec3(%.4f, %.4f, %.4f)" % tuple(c / 255.0 for c in rgb) for rgb in p))
    out = BEGIN
    out += pal("RT_TOASTER", TOASTER_PAL) + pal("RT_TOAST", TOAST_PAL)
    out += "const ivec4 RT_BOX[%d] = ivec4[](%s);\n" % (len(boxes), ", ".join("ivec4(%d, %d, %d, %d)" % b for b in boxes))
    out += "const int RT_AT[%d] = int[](%s);\n" % (len(at), ", ".join(str(a) for a in at))
    out += "const uint RT_PIX[%d] = uint[](\n" % len(words)
    for k in range(0, len(words), 10):
        out += "    " + ", ".join("0x%08xu" % w for w in words[k:k + 10]) + ("," if k + 10 < len(words) else "") + "\n"
    out += ");\n" + END
    return out


def main():
    back, bread, near = toaster_layers()
    toasts = toast_frames()
    sprites = back + near + bread + toasts          # 0-3, 4-7, 8 near slot, 9 far slot, 10-17: what retro.frag counts on
    text = open(FRAG, encoding="utf-8").read()
    a, b = text.index(BEGIN), text.index(END) + len(END)
    new = text[:a] + block(sprites) + text[b:]
    if "--sheet" in sys.argv:
        combos = [over(back[0], near[0]), over(back[1], bread[1], near[1]), over(back[2], bread[0], near[2]), over(back[3], bread[1], bread[0], near[3])]
        top, bottom = sheet(combos, TOASTER_PAL), sheet(toasts, TOAST_PAL)
        im = Image.new("RGBA", (max(top.width, bottom.width), top.height + bottom.height + 10), (24, 26, 40, 255))
        im.paste(top, (0, 0)), im.paste(bottom, (0, top.height + 10))
        im.save(sys.argv[sys.argv.index("--sheet") + 1])
    if "-n" in sys.argv:
        print("the retro toasters are as they should be" if new == text else "to write again: python3 -I tools/screensaver_retro_toasters.py")
        return 0 if new == text else 1
    open(FRAG, "w", encoding="utf-8").write(new)
    return 0


if __name__ == "__main__":
    sys.exit(main())
