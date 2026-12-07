#!/usr/bin/env python3
"""The visual README (3.0.48): the hero, the feature cards and the measured charts, in English and Spanish.

  python3 tools/readme_visuals.py renders BIN DIR    paint the interface with `BIN ctl hud` in a throwaway HOME
  python3 tools/readme_visuals.py compose DIR        compose the pictures into docs/img/readme/v3 (and v3/es)
  python3 tools/readme_visuals.py charts             only the SVG charts

Everything is painted on the CPU: the interface comes from `ctl hud` (no GPU, no window), the desktop and its windows are
drawn here with PIL, and the game crops are the ones already in docs/img/readme. No real desktop, user name, path or browser
tab ever enters a picture. The figures in the charts are the measured ones in CAMBIOS.md: change them only after measuring
again, and keep the hardware and conditions next to each one."""
import math, os, shutil, subprocess, sys, tempfile, time
from xml.sax.saxutils import escape as esc

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT = os.path.join(ROOT, "docs", "img", "readme", "v3")
FONT_R = os.path.join(ROOT, "assets", "fuentes", "Barlow-Regular.ttf")
FONT_B = os.path.join(ROOT, "assets", "fuentes", "Barlow-SemiBold.ttf")

# ---------------------------------------------------------------- texts
TEXT = {
 "en": {
  "hero_title": "SpatialHub", "hero_sub": "Your whole Linux desktop, games and videos in 3D",
  "hero_sub2": "Glasses-free on the Samsung Odyssey 3D  ·  ShaderHub on any other display",
  "depth": "depth the viewer builds", "near": "near", "far": "far",
  "w_editor": "notes.md", "w_term": "terminal", "w_files": "files", "w_player": "video", "w_game": "game",
  "game_depth": "the game's own depth", "smoke_game": "game",
  "two_d": "ShaderHub · any monitor",
  "spyro": "Spyro in the 3D session: from 8 to 206 fps (3.0.24)",
 },
 "es": {
  "hero_title": "SpatialHub", "hero_sub": "Todo tu escritorio Linux, juegos y vídeos en 3D",
  "hero_sub2": "Sin gafas en el Samsung Odyssey 3D  ·  ShaderHub en cualquier otra pantalla",
  "depth": "profundidad que hace el visor", "near": "cerca", "far": "lejos",
  "w_editor": "notas.md", "w_term": "terminal", "w_files": "archivos", "w_player": "vídeo", "w_game": "juego",
  "game_depth": "la profundidad del propio juego", "smoke_game": "juego",
  "two_d": "ShaderHub · cualquier monitor",
  "spyro": "Spyro en la sesión 3D: de 8 a 206 fps (3.0.24)",
 },
}

# ---------------------------------------------------------------- interface renders (ctl hud, CPU)
RENDERS = [  # name, settings section ("" = the tiles), extra environment
    ("home", "", {}), ("plugins", "plugins", {}), ("offload", "offload", {}),
    ("smoke", "smoke", {"SMOKE": "1"}),
]


def renders(binary, out):
    os.makedirs(out, exist_ok=True)
    for lang in ("en", "es"):
        for name, section, extra in RENDERS:
            with tempfile.TemporaryDirectory(prefix="readme-visuals-") as t:
                home = os.path.join(t, "home")
                cfg = os.path.join(home, ".config", "spatialhub")
                for d in (cfg, os.path.join(t, "run"), os.path.join(t, "state", "odysseyvk"), os.path.join(t, "data")):
                    os.makedirs(d, exist_ok=True)
                os.chmod(os.path.join(t, "run"), 0o700)
                open(os.path.join(cfg, "primeros-pasos-oculto"), "w").close()
                if extra.get("SMOKE"):
                    now = int(time.time())
                    with open(os.path.join(cfg, "smoke"), "w") as f:
                        f.write(f"1240440 depth-copy = reduced {now} 3.0.28 copy took 31 ms a frame\n"
                                f"1240440 hud-mask = off {now} 3.0.28 device lost twice\n")
                env = {"PATH": "/usr/bin:/bin", "HOME": home, "XDG_CONFIG_HOME": os.path.join(home, ".config"),
                       "XDG_DATA_HOME": os.path.join(t, "data"), "XDG_STATE_HOME": os.path.join(t, "state"),
                       "XDG_CACHE_HOME": os.path.join(t, "cache"), "XDG_RUNTIME_DIR": os.path.join(t, "run"),
                       "ODYSSEYVK_IDIOMA": lang, "ODYSSEYVK_STEAM_ABIERTO": "0", "SPATIALHUB_PLUGIN_PICKER": "0",
                       "SPATIALHUB_HUD_SCALE": "1", "ODYSSEYVK_HUD_PANEL": "3",
                       "ODYSSEYVK_HUD_PNG": os.path.join(out, f"{name}-{lang}.png")}
                if section:
                    env["SPATIALHUB_HUD_SETTINGS"] = section
                subprocess.run([binary, "ctl", "hud", "--w", "1920", "--h", "1080"], env=env,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
        # the head calibration's ring (3.0.44 and later) and the controller wheel are painted the same way
        print("painted", lang)


# ---------------------------------------------------------------- drawing helpers
def need_pil():
    global Image, ImageDraw, ImageFilter, ImageFont, np
    from PIL import Image, ImageDraw, ImageFilter, ImageFont  # noqa: F401
    import numpy as np  # noqa: F401


def F(size, bold=False):
    return ImageFont.truetype(FONT_B if bold else FONT_R, size)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def wallpaper(w, h):
    """A dusk sky over soft hills: no photo, nothing personal."""
    y = np.linspace(0, 1, h)[:, None]
    top, mid, low = np.array([28, 24, 72]), np.array([92, 52, 150]), np.array([214, 108, 140])
    col = np.where(y < 0.6, top + (mid - top) * (y / 0.6), mid + (low - mid) * ((y - 0.6) / 0.4))
    img = np.repeat(col[:, None, :], w, axis=1).reshape(h, w, 3)
    im = Image.fromarray(img.astype("uint8"), "RGB")
    d = ImageDraw.Draw(im, "RGBA")
    glow = Image.new("L", (w, h), 0)
    ImageDraw.Draw(glow).ellipse((w * 0.62, h * 0.48, w * 0.86, h * 0.9), fill=120)
    glow = glow.filter(ImageFilter.GaussianBlur(h * 0.08))
    im.paste(Image.new("RGB", (w, h), (255, 190, 150)), (0, 0), glow)
    for k, (base, amp, colr) in enumerate([(0.78, 0.05, (40, 30, 80, 255)), (0.86, 0.04, (26, 20, 56, 255))]):
        pts = [(0, h)]
        for x in range(0, w + 20, 20):
            pts.append((x, h * (base + amp * math.sin(x / w * 6.3 + k * 2.1) + amp * 0.5 * math.sin(x / w * 13 + k))))
        pts.append((w, h))
        d.polygon(pts, fill=colr)
    return im


def rounded(im, r):
    m = Image.new("L", im.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, im.size[0] - 1, im.size[1] - 1), r, fill=255)
    out = im.convert("RGBA")
    a = np.minimum(np.asarray(out)[..., 3], np.asarray(m))
    out.putalpha(Image.fromarray(a))
    return out


CODE = [(97, 175, 239), (198, 120, 221), (152, 195, 121), (229, 192, 123), (224, 108, 117), (171, 178, 191)]


def window(w, h, title, kind, content=None, seed=1):
    """A plain window: title bar with three dots and painted content."""
    import random
    rnd = random.Random(seed)
    tb = max(22, h // 18)
    im = Image.new("RGBA", (w, h), (30, 33, 44, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w, tb), fill=(42, 45, 58))
    for i, c in enumerate([(255, 95, 86), (255, 189, 46), (39, 201, 63)]):
        r = tb * 0.22
        cx = tb * 0.6 + i * tb * 0.7
        d.ellipse((cx - r, tb / 2 - r, cx + r, tb / 2 + r), fill=c)
    d.text((w / 2, tb / 2), title, font=F(int(tb * 0.55)), fill=(200, 204, 214), anchor="mm")
    body = (0, tb, w, h)
    if kind == "code":
        lh = max(8, h // 22)
        y = tb + lh
        while y < h - lh:
            x = 14 + rnd.choice([0, 0, 18, 36])
            for _ in range(rnd.randint(1, 4)):
                seg = rnd.randint(20, int(w * 0.25))
                if x + seg > w - 14:
                    break
                d.rounded_rectangle((x, y, x + seg, y + lh * 0.45), 2, fill=rnd.choice(CODE))
                x += seg + 8
            y += lh
    elif kind == "term":
        d.rectangle(body, fill=(14, 16, 22))
        lh = max(8, h // 20)
        y = tb + lh
        while y < h - lh:
            d.rounded_rectangle((14, y, 14 + 10, y + lh * 0.45), 2, fill=(126, 214, 165))
            d.rounded_rectangle((30, y, 30 + rnd.randint(40, int(w * 0.7)), y + lh * 0.45), 2, fill=(150, 156, 170))
            y += lh
    elif kind == "files":
        cols = 4
        cw = (w - 20) / cols
        for i in range(8):
            cx = 10 + (i % cols) * cw + cw / 2
            cy = tb + 20 + (i // cols) * cw * 0.85 + cw * 0.3
            s = cw * 0.28
            d.rounded_rectangle((cx - s, cy - s * 0.7, cx + s, cy + s * 0.7), 4, fill=(102, 184, 255) if i % 3 else (222, 170, 124))
            d.rounded_rectangle((cx - s * 0.8, cy + s, cx + s * 0.8, cy + s * 1.15), 2, fill=(120, 126, 140))
    elif kind == "player":
        sh = h - tb
        sky = np.linspace(0, 1, sh)[:, None]
        a, b = np.array([255, 140, 90]), np.array([90, 40, 120])
        col = b + (a - b) * sky
        pic = Image.fromarray(np.repeat(col[:, None, :], w, axis=1).reshape(sh, w, 3).astype("uint8"))
        pd = ImageDraw.Draw(pic)
        pd.ellipse((w * 0.55, sh * 0.35, w * 0.75, sh * 0.35 + w * 0.2), fill=(255, 220, 120))
        pd.polygon([(0, sh), (0, sh * 0.7), (w * 0.3, sh * 0.5), (w * 0.6, sh * 0.75), (w, sh * 0.55), (w, sh)], fill=(40, 24, 60))
        pd.rectangle((0, sh - 10, w, sh), fill=(0, 0, 0))
        pd.rectangle((0, sh - 10, w * 0.4, sh), fill=(102, 184, 255))
        im.paste(pic, (0, tb))
    elif kind == "image" and content is not None:
        c = content.convert("RGB").resize((w, h - tb), Image.LANCZOS)
        im.paste(c, (0, tb))
    im = rounded(im, 8)
    ImageDraw.Draw(im).rounded_rectangle((0, 0, w - 1, h - 1), 8, outline=(255, 255, 255, 40))
    return im


def coeffs(src, dst):
    """Perspective coefficients mapping dst points back to src (PIL wants the inverse)."""
    A, B = [], []
    for (x, y), (u, v) in zip(dst, src):
        A.append([x, y, 1, 0, 0, 0, -u * x, -u * y]); B.append(u)
        A.append([0, 0, 0, x, y, 1, -v * x, -v * y]); B.append(v)
    return np.linalg.solve(np.array(A, float), np.array(B, float)).tolist()


def place(canvas, img, quad, shadow=0.55, blur=18, offset=(10, 16)):
    """Paste img (RGBA) into a quad (tl, tr, br, bl) of canvas, with a soft shadow below it."""
    w, h = img.size
    W, H = canvas.size
    src = [(0, 0), (w, 0), (w, h), (0, h)]
    warped = img.transform((W, H), Image.PERSPECTIVE, coeffs(src, quad), Image.BICUBIC)
    if shadow:
        a = warped.split()[3].point(lambda v: int(v * shadow))
        sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        sh.putalpha(a)
        sh = sh.transform((W, H), Image.AFFINE, (1, 0, -offset[0], 0, 1, -offset[1])).filter(ImageFilter.GaussianBlur(blur))
        canvas.alpha_composite(sh)
    canvas.alpha_composite(warped)


def tilt(x, y, w, h, yaw=0.0, pitch=0.0):
    """A window rectangle seen turned a little in depth: yaw > 0 brings its right edge closer."""
    dy_l, dy_r = h * max(0, yaw), h * max(0, -yaw)
    dx_t, dx_b = w * max(0, pitch), w * max(0, -pitch)
    return [(x + dx_t, y + dy_l), (x + w - dx_t, y + dy_r), (x + w - dx_b, y + h - dy_r), (x + dx_b, y + h - dy_l)]


def taskbar(canvas):
    W, H = canvas.size
    d = ImageDraw.Draw(canvas, "RGBA")
    bh = max(26, H // 30)
    d.rectangle((0, H - bh, W, H), fill=(14, 15, 22, 230))
    for i, c in enumerate([(102, 184, 255), (126, 214, 165), (222, 170, 124), (168, 92, 246), (242, 102, 110)]):
        cx = W / 2 - 2 * bh + i * bh
        d.rounded_rectangle((cx - bh * 0.3, H - bh * 0.8, cx + bh * 0.3, H - bh * 0.2), 4, fill=c)
    d.text((W - 14, H - bh / 2), "14:32", font=F(int(bh * 0.5)), fill=(200, 204, 214), anchor="rm")
    d.rounded_rectangle((10, H - bh * 0.8, 10 + bh * 0.6, H - bh * 0.2), 4, fill=(232, 235, 240))


def panel_crop(path):
    """The hub's panel out of a 1920x1080 `ctl hud` render, opaque, with round corners."""
    im = Image.open(path).convert("RGBA").crop((246, 84, 1674, 1068))
    im.putalpha(255)
    return rounded(im, 14)


def badge(canvas, xy, text, size=22, fill=(13, 16, 22, 210), ink=(232, 235, 240), anchor="la"):
    d = ImageDraw.Draw(canvas, "RGBA")
    f = F(size, True)
    l, t, r, b = d.textbbox((0, 0), text, font=f)
    pad = size * 0.5
    x, y = xy
    if anchor == "ra":
        x -= (r - l) + 2 * pad
    d.rounded_rectangle((x, y, x + (r - l) + 2 * pad, y + (b - t) + 2 * pad * 0.8), size * 0.5, fill=fill)
    d.text((x + pad, y + pad * 0.8 - t), text, font=f, fill=ink)


def save_jpg(im, path, q=84):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.convert("RGB").save(path, "JPEG", quality=q, optimize=True, progressive=True)


def save_png(im, path, colors=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if colors:
        im = im.convert("RGB").quantize(colors=colors, method=Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG)
    im.save(path, "PNG", optimize=True)


# ---------------------------------------------------------------- pictures
def out_path(lang, name):
    return os.path.join(OUT, name) if lang == "en" else os.path.join(OUT, "es", name)


def hero(d, lang):
    T = TEXT[lang]
    W, H = 1600, 860
    c = wallpaper(W, H).convert("RGBA")
    game = Image.open(os.path.join(ROOT, "docs", "img", "readme", "game-and-depth.png")).convert("RGB")
    gw = game.size[0] // 2
    game_pic, game_depth = game.crop((0, 0, gw, game.size[1])), game.crop((gw, 0, game.size[0], game.size[1]))
    # far to near: each window at its own depth, smaller and dimmer when far
    layers = [
        (window(340, 230, T["w_files"], "files", seed=3), tilt(780, 36, 300, 200, yaw=-0.04), 0.2),
        (window(520, 330, T["w_editor"], "code", seed=1), tilt(30, 200, 460, 290, yaw=0.08), 0.4),
        (window(400, 250, T["w_term"], "term", seed=2), tilt(60, 560, 380, 236, yaw=0.06), 0.55),
        (window(640, 390, T["w_game"], "image", game_pic), tilt(960, 290, 610, 372, yaw=-0.1), 0.65),
    ]
    for img, quad, _ in layers:
        place(c, img, quad, shadow=0.5, blur=16)
    panel = panel_crop(os.path.join(d, f"home-{lang}.png"))
    pw = 640
    ph = int(panel.size[1] * pw / panel.size[0])
    px, py = 420, 250
    panel = panel.resize((pw, ph), Image.LANCZOS)
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(glow).rounded_rectangle((px - 14, py - 14, px + pw + 14, py + ph + 14), 26, fill=(102, 184, 255, 120))
    c.alpha_composite(glow.filter(ImageFilter.GaussianBlur(22)))
    place(c, panel, tilt(px, py, pw, ph, yaw=0.0), shadow=0.7, blur=26, offset=(16, 26))
    taskbar(c)
    dd = ImageDraw.Draw(c, "RGBA")
    dd.rounded_rectangle((36, 28, 720, 168), 18, fill=(13, 16, 22, 200))
    dd.text((62, 40), T["hero_title"], font=F(64, True), fill=(232, 235, 240))
    dd.text((64, 112), T["hero_sub"], font=F(26, True), fill=(102, 184, 255))
    dd.text((64, 142), T["hero_sub2"], font=F(18), fill=(190, 196, 210))
    # what the viewer builds: one grey per window, nearer is lighter (an illustration of the same layout)
    iw, ih = 300, 170
    dm = Image.new("L", (W, H), 18)
    dmd = ImageDraw.Draw(dm)
    for (img, quad, depth) in layers:
        dmd.polygon(quad, fill=int(40 + depth * 170))
    dmd.polygon(tilt(px, py, pw, ph), fill=245)
    dm = dm.resize((iw, ih), Image.LANCZOS).convert("RGBA")
    dm = rounded(dm, 10)
    x0, y0 = W - iw - 36, 28
    dd.rounded_rectangle((x0 - 10, y0 - 10, x0 + iw + 10, y0 + ih + 66), 14, fill=(13, 16, 22, 215))
    c.alpha_composite(dm, (x0, y0))
    dd.text((x0, y0 + ih + 8), T["depth"], font=F(17, True), fill=(232, 235, 240))
    gy = y0 + ih + 44
    dd.text((x0, gy), T["near"], font=F(14), fill=(154, 163, 178), anchor="lm")
    for k in range(180):
        g = int(245 - k * 1.25)
        dd.rectangle((x0 + 50 + k, gy - 5, x0 + 51 + k, gy + 5), fill=(g, g, g))
    dd.text((x0 + 240, gy), T["far"], font=F(14), fill=(154, 163, 178), anchor="lm")
    save_jpg(c, out_path(lang, "hero.jpg"), q=86)


def card_canvas(W=880, H=500):
    return wallpaper(W, H).convert("RGBA")


def card_full3d(d, lang):
    T = TEXT[lang]
    c = card_canvas()
    game = Image.open(os.path.join(ROOT, "docs", "img", "readme", "game-and-depth.png")).convert("RGB")
    gw = game.size[0] // 2
    pic, dep = game.crop((0, 0, gw, game.size[1])), game.crop((gw, 0, game.size[0], game.size[1]))
    place(c, window(330, 220, T["w_editor"], "code", seed=5), tilt(30, 40, 300, 200, yaw=0.08), blur=12)
    place(c, window(300, 200, T["w_player"], "player"), tilt(560, 30, 280, 186, yaw=-0.07), blur=12)
    place(c, window(560, 340, T["w_game"], "image", pic), tilt(150, 130, 540, 330, yaw=0.0), blur=18, shadow=0.7)
    dep_im = rounded(dep.resize((240, int(240 * dep.size[1] / dep.size[0])), Image.LANCZOS).convert("RGBA"), 8)
    place(c, dep_im, tilt(610, 300, 240, dep_im.size[1], yaw=-0.06), blur=10)
    badge(c, (614, 300 + dep_im.size[1] + 8), T["game_depth"], size=15)
    taskbar(c)
    save_jpg(c, out_path(lang, "card-full3d.jpg"))


def card_panel(d, lang, name, render, extra=None):
    c = card_canvas()
    place(c, window(360, 240, TEXT[lang]["w_editor"], "code", seed=7), tilt(20, 30, 330, 220, yaw=0.07), blur=12)
    place(c, window(320, 220, TEXT[lang]["w_term"], "term", seed=8), tilt(560, 250, 300, 200, yaw=-0.06), blur=12)
    p = panel_crop(os.path.join(d, f"{render}-{lang}.png"))
    pw = 700
    ph = int(p.size[1] * pw / p.size[0])
    p = p.resize((pw, ph), Image.LANCZOS)
    place(c, p, tilt(90, 24, pw, ph), shadow=0.7, blur=20)
    if extra:
        extra(c)
    taskbar(c)
    save_jpg(c, out_path(lang, name))


def card_settings(d, lang):
    c = card_canvas()
    p1 = panel_crop(os.path.join(d, f"home-{lang}.png"))
    p2 = panel_crop(os.path.join(d, f"plugins-{lang}.png"))
    w1 = 560
    p1 = p1.resize((w1, int(p1.size[1] * w1 / p1.size[0])), Image.LANCZOS)
    p2 = p2.resize((w1, int(p2.size[1] * w1 / p2.size[0])), Image.LANCZOS)
    place(c, p1, tilt(24, 26, w1, p1.size[1], yaw=0.05), shadow=0.6, blur=16)
    place(c, p2, tilt(300, 90, w1, p2.size[1], yaw=-0.03), shadow=0.7, blur=20)
    taskbar(c)
    save_jpg(c, out_path(lang, "card-settings.jpg"))


def card_wheel(d, lang, wheel_png):
    c = card_canvas()
    place(c, window(420, 280, TEXT[lang]["w_editor"], "code", seed=11), tilt(30, 40, 400, 266, yaw=0.06), blur=12)
    place(c, window(380, 250, TEXT[lang]["w_player"], "player"), tilt(440, 60, 380, 250, yaw=-0.06), blur=12)
    place(c, window(300, 190, TEXT[lang]["w_files"], "files", seed=12), tilt(80, 300, 300, 170, yaw=0.04), blur=12)
    wh = Image.open(wheel_png).convert("RGBA").crop((975, 377, 1361, 763))
    wh = wh.resize((340, 340), Image.LANCZOS)
    c.alpha_composite(wh, (500, 120))
    taskbar(c)
    save_jpg(c, out_path(lang, "card-wheel.jpg"))


def card_calibration(lang, ring_png):
    im = Image.open(ring_png).convert("RGB").resize((880, 495), Image.LANCZOS)
    save_jpg(im, out_path(lang, "card-calibration.jpg"))


def card_2d(lang, png):
    c = card_canvas()
    place(c, window(360, 240, TEXT[lang]["w_editor"], "code", seed=21), tilt(20, 30, 330, 220, yaw=0.07), blur=12)
    p = Image.open(png).convert("RGBA").crop((0, 0, 1366, 768))
    p.putalpha(255)
    p = rounded(p, 12)
    pw = 680
    p = p.resize((pw, int(p.size[1] * pw / p.size[0])), Image.LANCZOS)
    place(c, p, tilt(170, 26, pw, p.size[1]), shadow=0.7, blur=20)
    taskbar(c)
    save_jpg(c, out_path(lang, "card-2d.jpg"))


def copy_scaled(src, dst, width=880, q=84):
    im = Image.open(src).convert("RGB")
    im = im.resize((width, int(im.size[1] * width / im.size[0])), Image.LANCZOS)
    save_jpg(im, dst, q)


# ---------------------------------------------------------------- charts (SVG, measured)
BG, CARD, EDGE, INK, DIM = "#0d1016", "#151a23", "#263042", "#e8ebf0", "#9aa3b2"
BLUE, RED, AMBER, GREEN, PURPLE, GREY = "#66B8FF", "#F2666E", "#DEAA7C", "#7ED6A5", "#A85CF6", "#56606f"
FONT = "'Segoe UI', system-ui, -apple-system, 'Helvetica Neue', Arial, sans-serif"


def svg(w, h, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" font-family="{FONT}">\n'
            f'<rect width="{w}" height="{h}" rx="16" fill="{BG}"/>\n{body}</svg>\n')


def tx(x, y, s, size=15, color=INK, weight=400, anchor="start"):
    return f'<text x="{x}" y="{y}" font-size="{size}" fill="{color}" font-weight="{weight}" text-anchor="{anchor}">{esc(s)}</text>\n'


CH = {
 "en": {
  "weft_t": "Weft: what reaches the screen", "weft_s": "a game at 60 real fps on a 165 Hz monitor · the rule each mode follows, not a benchmark",
  "real": "real", "gen": "generated", "cap": "165 Hz refresh",
  "fifo": "FIFO / Just in time", "mbx": "Mailbox", "off": "x0: Weft armed but off",
  "weft_n": "Mailbox shows every generated frame (60 × 6 = 360 a second); FIFO and Just in time stop at the refresh (CAMBIOS 3.0).",
  "m_t": "Measured, before → after", "m_s": "each figure from CAMBIOS.md, with its hardware and conditions",
  "rows": [
   ("Weft on striped fabric", "picture quality, dB (higher is better)", 19.6, 46.5, 50, "dB", "test scene, x2 · 3.0"),
   ("Mailbox step evenness", "irregularity, 0 = perfect (lower is better)", 0.58, 0.36, 0.6, "", "NINJA GAIDEN 2, x6, 165 Hz · 3.0.26"),
   ("24/25 fps video at x6", "frame time jitter, ms (lower is better)", 7.9, 1.8, 8, "ms", "3.0"),
   ("Spyro in the 3D session", "frames a second (higher is better)", 8, 206, 220, "fps", "RTX 4090, 2560x1440, depth-copy fix · 3.0.24"),
   ("Neural on the second card", "Raji, frames a second (higher is better)", 47.8, 67.6, 80.3, "fps", "RTX 4090 + RTX 5080 on PCIe 4.0 x4; 80.3 with no model · 3.0"),
   ("Detail where you look", "network time, ms (lower is better)", 30.6, 15.5, 32, "ms", "Raji at 4K, RTX 4090, Intense: game 24 → 37 fps · 3.0"),
  ],
  "before": "before", "after": "after",
  "o_t": "Offload: two cards, one game", "o_s": "the network's round trip, measured in Raji (DLSS 1920x1080 → 3840x2160)",
  "o_a": "RTX 4090 · draws the game", "o_a2": ["the game and DLSS", "sends 12 bytes a pixel", "lands the answer 1–2 frames late"],
  "o_b": "RTX 5080 · second card", "o_b2": ["runs the neural network", "6.7 ms a frame", "answers 13 ms after the send"],
  "o_out": "12 B/px out", "o_back": "4 B/px back", "o_link": "PCIe 4.0 x4",
  "o_bars": [("Neural on the game's card", 47.8, RED), ("Round trip to the second card", 67.6, GREEN), ("No model (ceiling)", 80.3, GREY)],
  "o_foot": "Raji: An Ancient Epic · RTX 4090 (PCIe 4.0 x16, also driving the 3D session) + RTX 5080 (PCIe 4.0 x4) · CAMBIOS 3.0",
  "o_fps": "fps", "o_n": "Weft and ShaderBeam can move to the other card too. Settings › Offload shows what would cross your link.",
 },
 "es": {
  "weft_t": "Weft: lo que llega a la pantalla", "weft_s": "un juego a 60 cuadros reales en un monitor de 165 Hz · la regla de cada modo, no una medida",
  "real": "reales", "gen": "generados", "cap": "refresco de 165 Hz",
  "fifo": "FIFO / Justo a tiempo", "mbx": "Mailbox", "off": "x0: Weft armado pero apagado",
  "weft_n": "Mailbox muestra cada cuadro generado (60 × 6 = 360 por segundo); FIFO y Justo a tiempo paran en el refresco (CAMBIOS 3.0).",
  "m_t": "Medido, antes → después", "m_s": "cada cifra sale de CAMBIOS.md, con su equipo y sus condiciones",
  "rows": [
   ("Weft en tejidos de rayas", "calidad de imagen, dB (más es mejor)", 19.6, 46.5, 50, "dB", "escena de prueba, x2 · 3.0"),
   ("Pasos parejos en Mailbox", "irregularidad, 0 = perfecto (menos es mejor)", 0.58, 0.36, 0.6, "", "NINJA GAIDEN 2, x6, 165 Hz · 3.0.26"),
   ("Vídeo de 24/25 a x6", "variación de cada imagen, ms (menos es mejor)", 7.9, 1.8, 8, "ms", "3.0"),
   ("Spyro en la sesión 3D", "cuadros por segundo (más es mejor)", 8, 206, 220, "fps", "RTX 4090, 2560x1440, copia de profundidad · 3.0.24"),
   ("Neuronal en la otra tarjeta", "Raji, cuadros por segundo (más es mejor)", 47.8, 67.6, 80.3, "fps", "RTX 4090 + RTX 5080 en PCIe 4.0 x4; 80,3 sin modelo · 3.0"),
   ("Detalle donde miras", "tiempo de la red, ms (menos es mejor)", 30.6, 15.5, 32, "ms", "Raji a 4K, RTX 4090, Intenso: juego 24 → 37 fps · 3.0"),
  ],
  "before": "antes", "after": "después",
  "o_t": "Offload: dos tarjetas, un juego", "o_s": "la ida y vuelta de la red, medida en Raji (DLSS 1920x1080 → 3840x2160)",
  "o_a": "RTX 4090 · dibuja el juego", "o_a2": ["el juego y DLSS", "manda 12 bytes por punto", "aplica la respuesta 1–2 cuadros tarde"],
  "o_b": "RTX 5080 · la otra tarjeta", "o_b2": ["corre la red neuronal", "6,7 ms por cuadro", "responde 13 ms después del envío"],
  "o_out": "12 B/punto ida", "o_back": "4 B/punto vuelta", "o_link": "PCIe 4.0 x4",
  "o_bars": [("Neuronal en la tarjeta del juego", 47.8, RED), ("Ida y vuelta a la otra tarjeta", 67.6, GREEN), ("Sin modelo (techo)", 80.3, GREY)],
  "o_foot": "Raji: An Ancient Epic · RTX 4090 (PCIe 4.0 x16, con la sesión 3D abierta) + RTX 5080 (PCIe 4.0 x4) · CAMBIOS 3.0",
  "o_fps": "fps", "o_n": "Weft y ShaderBeam también pueden ir a la otra tarjeta. Ajustes › Offload dice qué cruzaría tu enlace.",
 },
}


def num(v, lang):
    s = f"{v:g}"
    return s.replace(".", ",") if lang == "es" else s


def chart_weft(lang):
    C = CH[lang]
    W, H = 880, 430
    b = tx(32, 44, C["weft_t"], 24, INK, 700) + tx(32, 70, C["weft_s"], 14, DIM)
    x0, y0, y1 = 80, 100, 340
    top = 380.0
    sc = (y1 - y0) / top
    b += f'<line x1="{x0}" y1="{y1}" x2="{W - 30}" y2="{y1}" stroke="{EDGE}" stroke-width="1.5"/>\n'
    for v in (0, 100, 200, 300):
        yy = y1 - v * sc
        b += f'<line x1="{x0}" y1="{yy}" x2="{W - 30}" y2="{yy}" stroke="{EDGE}" stroke-width="0.6" stroke-dasharray="3 4"/>\n'
        b += tx(x0 - 10, yy + 5, str(v), 12, DIM, 400, "end")
    capy = y1 - 165 * sc
    b += f'<line x1="{x0}" y1="{capy}" x2="{W - 30}" y2="{capy}" stroke="{AMBER}" stroke-width="1.5" stroke-dasharray="6 4"/>\n'
    b += tx(x0 + 8, capy - 6, C["cap"], 12, AMBER, 600)
    gw = (W - 30 - x0) / 7
    bw = gw * 0.3
    for m in range(7):
        gx = x0 + gw * m + gw * 0.12
        for k, mode in enumerate(("fifo", "mbx")):
            total = 60 * max(1, m) if m else 60
            shown = min(total, 165) if mode == "fifo" else total
            real = 60
            gen = max(0, shown - real) if m >= 2 else 0
            bx = gx + k * (bw + 6)
            yr = y1 - real * sc
            b += f'<rect x="{bx:.1f}" y="{yr:.1f}" width="{bw:.1f}" height="{real * sc:.1f}" fill="{GREY}" rx="2"/>\n'
            if gen:
                yg = yr - gen * sc
                colr = BLUE if mode == "fifo" else GREEN
                b += f'<rect x="{bx:.1f}" y="{yg:.1f}" width="{bw:.1f}" height="{gen * sc:.1f}" fill="{colr}" rx="2"/>\n'
                b += tx(bx + bw / 2, yg - 5, str(shown), 11, INK, 600, "middle")
        b += tx(gx + bw + 3, y1 + 20, f"x{m}", 14, INK, 700, "middle")
    ly = 382
    for i, (lab, colr) in enumerate([(C["real"], GREY), (C["gen"] + " · " + C["fifo"], BLUE), (C["gen"] + " · " + C["mbx"], GREEN)]):
        lx = 32 + i * 250
        b += f'<rect x="{lx}" y="{ly - 11}" width="14" height="14" rx="3" fill="{colr}"/>\n' + tx(lx + 20, ly, lab, 13, INK)
    b += tx(32, 412, C["weft_n"] + " " + C["off"] + ".", 12, DIM)
    return svg(W, H, b)


def chart_measured(lang):
    C = CH[lang]
    rows = C["rows"]
    W = 880
    rh = 92
    H = 100 + rh * len(rows) + 8
    b = tx(32, 44, C["m_t"], 24, INK, 700) + tx(32, 70, C["m_s"], 14, DIM)
    for k, (lab, colr, op) in enumerate([(C["before"], RED, 0.6), (C["after"], GREEN, 0.85)]):
        lx = W - 210 + k * 100
        b += f'<rect x="{lx}" y="31" width="14" height="14" rx="3" fill="{colr}" opacity="{op}"/>\n' + tx(lx + 20, 43, lab, 13, INK)
    x0, x1 = 310, W - 90
    for i, (name, what, before, after, top, unit, cond) in enumerate(rows):
        y = 100 + i * rh
        b += tx(32, y + 18, name, 16, INK, 700) + tx(32, y + 38, what, 12, DIM) + tx(x0, y + 74, cond, 11, DIM)
        for k, (v, colr, lab) in enumerate([(before, RED, C["before"]), (after, GREEN, C["after"])]):
            yy = y + 6 + k * 26
            w = max(3, (x1 - x0) * v / top)
            b += f'<rect x="{x0}" y="{yy}" width="{w:.1f}" height="20" rx="4" fill="{colr}" opacity="{0.85 if k else 0.6}"/>\n'
            b += tx(x0 + w + 8, yy + 15, f"{num(v, lang)} {unit}".strip(), 14, INK, 700 if k else 400)
        if i < len(rows) - 1:
            b += f'<line x1="32" y1="{y + rh - 8}" x2="{W - 32}" y2="{y + rh - 8}" stroke="{EDGE}" stroke-width="1"/>\n'
    return svg(W, H, b)


def chart_offload(lang):
    C = CH[lang]
    W, H = 880, 470
    b = tx(32, 44, C["o_t"], 24, INK, 700) + tx(32, 70, C["o_s"], 14, DIM)

    def box(x, y, title, lines, colr):
        s = f'<rect x="{x}" y="{y}" width="290" height="150" rx="14" fill="{CARD}" stroke="{colr}" stroke-width="2"/>\n'
        s += tx(x + 18, y + 32, title, 16, colr, 700)
        for k, l in enumerate(lines):
            s += tx(x + 18, y + 64 + k * 26, "· " + l, 14, INK)
        return s
    b += box(32, 96, C["o_a"], C["o_a2"], BLUE) + box(W - 322, 96, C["o_b"], C["o_b2"], GREEN)
    ax0, ax1 = 32 + 290 + 10, W - 322 - 10
    b += f'<line x1="{ax0}" y1="146" x2="{ax1 - 8}" y2="146" stroke="{BLUE}" stroke-width="3"/>\n'
    b += f'<path d="M{ax1 - 10},139 L{ax1},146 L{ax1 - 10},153 Z" fill="{BLUE}"/>\n'
    b += f'<line x1="{ax1}" y1="206" x2="{ax0 + 8}" y2="206" stroke="{GREEN}" stroke-width="3"/>\n'
    b += f'<path d="M{ax0 + 10},199 L{ax0},206 L{ax0 + 10},213 Z" fill="{GREEN}"/>\n'
    mid = (ax0 + ax1) / 2
    b += tx(mid, 136, C["o_out"], 13, INK, 600, "middle") + tx(mid, 230, C["o_back"], 13, INK, 600, "middle")
    b += f'<rect x="{mid - 52}" y="164" width="104" height="24" rx="12" fill="{EDGE}"/>\n' + tx(mid, 181, C["o_link"], 12, AMBER, 700, "middle")
    x0, x1 = 300, W - 90
    for i, (lab, v, colr) in enumerate(C["o_bars"]):
        y = 284 + i * 40
        w = (x1 - x0) * v / 85
        b += tx(32, y + 17, lab, 14, INK, 600)
        b += f'<rect x="{x0}" y="{y}" width="{w:.1f}" height="24" rx="5" fill="{colr}"/>\n'
        b += tx(x0 + w + 8, y + 17, f"{num(v, lang)} {C['o_fps']}", 14, INK, 700)
    b += tx(32, 430, C["o_n"], 12, DIM)
    b += tx(32, 452, C["o_foot"], 11, GREY)
    return svg(W, H, b)


def charts():
    for lang in ("en", "es"):
        for name, fn in (("chart-weft.svg", chart_weft), ("chart-measured.svg", chart_measured), ("chart-offload.svg", chart_offload)):
            p = out_path(lang, name)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "w") as f:
                f.write(fn(lang))


def compose(d, extra):
    """d: the ctl hud renders (renders BIN d). extra: a folder with ring-LANG.png (head calibration), wheel-desktop-LANG.png
    and plain-home-LANG.png (ShaderHub on a 2D monitor), painted the same way by the branches that added them."""
    need_pil()
    for lang in ("en", "es"):
        hero(d, lang)
        card_full3d(d, lang)
        card_settings(d, lang)
        card_panel(d, lang, "card-smoke.jpg", "smoke",
                   lambda c: badge(c, (860, 400), TEXT[lang]["spyro"], size=17, fill=(13, 16, 22, 225), anchor="ra"))
        card_wheel(d, lang, os.path.join(extra, f"wheel-desktop-{lang}.png"))
        card_calibration(lang, os.path.join(extra, f"ring-{lang}.png"))
        card_2d(lang, os.path.join(extra, f"plain-home-{lang}.png"))
    # the plugins' own pictures, painted the same way in their repositories (neutral: shared by both languages)
    for src, name in (("neural-hero.jpg", "card-neural.jpg"), ("neural-zones.jpg", "card-zones.jpg"),
                      ("neural-looks.jpg", "card-looks.jpg"), ("scenes-over-windows.png", "card-plugins.jpg")):
        if os.path.exists(os.path.join(extra, src)):
            copy_scaled(os.path.join(extra, src), os.path.join(OUT, name))
    charts()


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["renders"] and len(a) == 3:
        renders(a[1], a[2])
    elif a[:1] == ["compose"] and len(a) == 3:
        compose(a[1], a[2])
    elif a[:1] == ["charts"]:
        charts()
    else:
        print(__doc__)
        sys.exit(2)
