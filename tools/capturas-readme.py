#!/usr/bin/env python3
"""The README's images (v1.07), in English (docs/img) and in Spanish (docs/img/es).

  python3 tools/capturas-readme.py

Those of the interface are painted with `spatialhub ctl hud` in a separate HOME (nothing touches the real
configuration or opens windows); Steam's library is read, without touching it, through a link. Those of the
depth are measurements of real frames (v0.89 and v0.90): here only their labels are repainted in each
language, over the image kept in docs/img/fuente."""
import os, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw, ImageFont

RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BIN = os.path.join(RAIZ, "build", "spatialhub")
FUENTE = "/usr/share/fonts/TTF/DejaVuSans.ttf"
W, H = 3840, 2160   # the Odyssey's panel: everything comes out at double size, sharp
CORRIDA_ATAJOS = int(os.environ.get("CORRIDA_ATAJOS", "600"))   # (v1.16) the network goes before the shortcuts (v1.17: and its checkbox)
CORRIDA_REDES = int(os.environ.get("CORRIDA_REDES", "220"))     # (v1.17) the two network lists in sight

def fondo(w, h):
    """a fake desktop: purple and blue gradient"""
    im = Image.new("RGB", (w, h))
    px = im.load()
    for y in range(h):
        for x in range(0, w):
            t = x / max(1, w - 1); u = y / max(1, h - 1)
            px[x, y] = (int(70 + 90 * (1 - t) * (1 - u) + 40 * u), int(48 + 30 * u), int(120 + 80 * t))
    return im

def pinta(casa, estado, lengua, nombre, **env):
    salida = os.path.join(casa, nombre + ".png")
    e = dict(os.environ, HOME=casa, XDG_CONFIG_HOME=os.path.join(casa, ".config"), XDG_STATE_HOME=estado,
             ODYSSEYVK_IDIOMA=lengua, ODYSSEYVK_HUD_PNG=salida, ODYSSEYVK_HUD_ANCHO="1160")
    e.update({k: str(v) for k, v in env.items()})
    subprocess.run([BIN, "ctl", "hud", "--w", str(W), "--h", str(H)], env=e, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    im = Image.open(salida).convert("RGBA")
    return im

def sobre(im, caja, margen=48):
    """cuts `caja` out of the transparent layer and puts it over the gradient"""
    x0, y0, x1, y1 = caja
    x0, y0 = max(0, x0 - margen), max(0, y0 - margen)
    x1, y1 = min(im.width, x1 + margen), min(im.height, y1 + margen)
    c = im.crop((x0, y0, x1, y1))
    bg = fondo(c.width, c.height).convert("RGBA")
    bg.alpha_composite(c)
    return bg.convert("RGB")

def caja_alfa(im, zona):
    return im.crop(zona).getbbox() and tuple(a + b for a, b in zip(im.crop(zona).getbbox(), (zona[0], zona[1]) * 2))

def guarda(im, ruta, ancho=None):
    if ancho and im.width > ancho:
        im = im.resize((ancho, round(im.height * ancho / im.width)), Image.LANCZOS)
    os.makedirs(os.path.dirname(ruta), exist_ok=True)
    im.save(ruta, optimize=True)
    print("  ", os.path.relpath(ruta, RAIZ), im.size)

def interfaz(lengua, destino):
    tmp = tempfile.mkdtemp(prefix="capturas-")
    casa, estado = os.path.join(tmp, "home"), os.path.join(tmp, "state")
    os.makedirs(os.path.join(casa, ".config", "spatialhub"))
    os.makedirs(os.path.join(estado, "odysseyvk"))
    with open(os.path.join(casa, ".config", "spatialhub", "serve.conf"), "w") as f:
        f.write("bandeja = si\nbarra_tareas = si\n")
    version = open(os.path.join(RAIZ, "VERSION")).read().strip()
    # (v1.12) GitHub with one version more: the version row in Ajustes and the card say the same
    siguiente = "%.2f" % (float(version) + 0.01)
    with open(os.path.join(estado, "odysseyvk", "actualizacion"), "w") as f:
        f.write("remota = %s\nhora = %d\n" % (siguiente, int(time.mktime(time.strptime("2026-11-26 09:30", "%Y-%m-%d %H:%M")))))
    steam = os.path.expanduser("~/.local/share/Steam")
    if os.path.isdir(steam):
        os.makedirs(os.path.join(casa, ".local", "share"))
        os.symlink(steam, os.path.join(casa, ".local", "share", "Steam"))
    try:
        mitad = (W // 2, 0, W, H)
        # (v1.12) the pill in Auto with its menu open; the question card no longer exists
        im = pinta(casa, estado, lengua, "pastilla", ODYSSEYVK_HUD_RECORDAR=0, ODYSSEYVK_HUD_FOCO=1,
                   ODYSSEYVK_HUD_MENU_NORMAL=1)
        guarda(sobre(im, caja_alfa(im, (W // 2, 0, W, 1300))), os.path.join(destino, "pill.png"), 1000)
        # the panel: first time (without a network), games, settings. (v1.16) Full screen, with the veil over the whole
        # canvas: the middle is cut out (the tiles and the card, 980 wide at scale 2), with the top bar.
        # (v1.17) the middle measures 1160; (v1.79) the tabs above the card and the options below it
        contenido = (W // 2 - 1208, 136, W // 2 + 1208, 2148)
        im = pinta(casa, estado, lengua, "primera", ODYSSEYVK_HUD_PANEL=0)
        guarda(sobre(im, contenido, 0), os.path.join(destino, "first-run.png"), 1400)
        # (v1.12) from here on, as with the network in place: `modelo` points to an empty file of the separate HOME and
        # the panel does not put the notice that it is missing (the real folder is not even looked at)
        # (v1.16) the FP16 in the folder: a sparse file of its size (it takes no disk), so it comes out ticked and downloaded
        modelos = os.path.join(casa, ".local", "share", "odysseyvk", "models")
        os.makedirs(modelos, exist_ok=True)
        with open(os.path.join(modelos, "depth_anything_v2_small_fp16.onnx"), "wb") as f:
            f.truncate(49642442)
        im = pinta(casa, estado, lengua, "juegos", ODYSSEYVK_HUD_PANEL=1)
        guarda(sobre(im, contenido, 0), os.path.join(destino, "games.png"), 1400)
        # (v1.15) a game's integrations (Cyberpunk, with its own marked with a dot), with the panel tall: its launch
        # options are read, without touching them, from Steam's localconfig.vdf through the link (nothing is written)
        im = pinta(casa, estado, lengua, "integraciones", ODYSSEYVK_HUD_PANEL=2, ODYSSEYVK_HUD_INTEG=1091500)
        guarda(sobre(im, contenido, 0), os.path.join(destino, "integrations.png"), 1400)
        # (v1.12) the whole Ajustes tab, with the panel tall: performance, smoothness, head and program
        im = pinta(casa, estado, lengua, "programa", ODYSSEYVK_HUD_PANEL=3)
        programa = sobre(im, contenido, 0)
        im = pinta(casa, estado, lengua, "act", ODYSSEYVK_HUD_ACTUALIZACION=siguiente)
        act = sobre(im, caja_alfa(im, (W // 2, H // 2, W, H)))
        hoja = fondo(programa.width + act.width, max(programa.height, act.height))
        hoja.paste(programa, (0, 0))
        hoja.paste(act, (programa.width, hoja.height - act.height))
        guarda(hoja, os.path.join(destino, "settings-program.png"), 1800)
        # (v1.12) without language.png: the language is one more row of Ajustes, seen in settings-program.png
        im = pinta(casa, estado, lengua, "atajos", ODYSSEYVK_HUD_PANEL=0, ODYSSEYVK_HUD_CORRIDA=CORRIDA_ATAJOS,
                   ODYSSEYVK_HUD_CAPTURA="prof+")
        guarda(sobre(im, contenido, 0), os.path.join(destino, "shortcuts.png"), 1400)
        im = pinta(casa, estado, lengua, "aviso", ODYSSEYVK_HUD_AVISO=1)
        guarda(sobre(im, caja_alfa(im, (W // 2, H // 2, W, H))), os.path.join(destino, "card.png"), 1100)
        # (v1.17) the two network lists: the FP16 downloaded and set, the FP32 to be downloaded and the video one
        # downloaded and ticked (another sparse file of its size)
        video = os.path.join(modelos, "video_depth_anything_small_fp32.onnx")
        with open(video, "wb") as f:
            f.truncate(116528885)
        with open(os.path.join(casa, ".config", "spatialhub", "serve.conf"), "a") as f:
            f.write("modelo_video = %s\n" % video)
        im = pinta(casa, estado, lengua, "redes", ODYSSEYVK_HUD_PANEL=0, ODYSSEYVK_HUD_CORRIDA=CORRIDA_REDES)
        guarda(sobre(im, contenido, 0), os.path.join(destino, "networks.png"), 1400)
        # (v1.17) the debug view: a fake 3D session (the hub and the viewer's state, with what was measured with the FP16
        # on the RTX 5080) and, behind, the debug view of the ship in docs/img/fuente/depth-debug.png (its right half,
        # 800 x 450 under the labels' strip)
        hub, est = os.path.join(estado, "odysseyvk", "hub"), os.path.join(estado, "odysseyvk", "estado")
        with open(hub, "w") as f:
            f.write("sesion = video\nsesion_modo = conv\n")
        with open(est, "w") as f:
            f.write("fps = 120.0\nmapa_ms = 10.5\nmapas_s = 6.0\nred_ms = 4.3\nver_profundidad = si\nconversor = puesto\n"
                    "modelo = %s\ntarjeta = NVIDIA\nprof_juego = -\n" % os.path.join(modelos, "depth_anything_v2_small_fp16.onnx"))
        try:
            im = pinta(casa, estado, lengua, "depuracion", ODYSSEYVK_HUD_PANEL=0, ODYSSEYVK_HUD_SESION=1,
                       ODYSSEYVK_HUD_DEPURACION=1, ODYSSEYVK_HUD_PASTILLA=0)
        finally:
            os.remove(hub)
            os.remove(est)
        # (v1.18) the FPS box tile's menu (with the same ticked as comes out in the box: the two NVIDIA ones with
        # temperature, memory and power, the processor, the memory and the frame time; the cards, this machine's) next to
        # the box with those sample rows (measured here on 27 Nov), with a game without DLSS
        try:
            uuids = subprocess.run(["nvidia-smi", "--query-gpu=uuid,name", "--format=csv,noheader"], capture_output=True,
                                   text=True, timeout=10).stdout.splitlines()
        except Exception:
            uuids = []
        claves = [l.split(",")[0].strip() for l in uuids if "4090" in l or "5080" in l]
        with open(os.path.join(casa, ".config", "spatialhub", "serve.conf"), "a") as f:
            f.write("monitor = %s\n" % ",".join(["gpu:" + c for c in claves] + ["temp", "vram", "vatios", "cpu", "cputemp", "ram", "ms"]))
        im = pinta(casa, estado, lengua, "menu-monitor", ODYSSEYVK_HUD_PANEL=0, ODYSSEYVK_HUD_MENU_TESELA="fps_juego")
        menu = sobre(im, (1800, 950, 2360, 2148), 0)   # (v1.79) upwards, over its option
        im = pinta(casa, estado, lengua, "cuadrito", ODYSSEYVK_HUD_ASK=0, ODYSSEYVK_HUD_FPS=2, ODYSSEYVK_HUD_MONITOR=1)
        cuadro = sobre(im, caja_alfa(im, (W // 2, 0, W, 600)))
        hoja = fondo(menu.width + cuadro.width + 40, max(menu.height, cuadro.height))
        hoja.paste(menu, (0, 0))
        hoja.paste(cuadro, (menu.width + 40, 0))
        guarda(hoja, os.path.join(destino, "monitor.png"), 1600)
        nave = Image.open(os.path.join(RAIZ, "docs", "img", "fuente", "depth-debug.png")).convert("RGB")
        prof = nave.crop((816, 40, 1616, 490)).resize((W, H), Image.LANCZOS).convert("RGBA")
        prof.alpha_composite(im)
        guarda(prof.convert("RGB"), os.path.join(destino, "debug-view.png"), 1400)
    finally:
        shutil.rmtree(tmp)

ROTULOS = {
    # image: [(strip y0, y1, [(x, colour, en, es), ...]), ...], font size
    "player-bar.png": (26, [
        (0, 44, [(14, (240, 110, 110), "BEFORE: behind the bar, both copies of the video", "ANTES: detrás de la barra, las dos copias del vídeo")]),
        (274, 318, [(14, (120, 220, 140), "NOW: the video goes on, soft and dimmed, with the controls on top", "AHORA: el vídeo sigue, suave y atenuado, con los mandos encima")]),
        (548, 592, [(14, (240, 110, 110), "BEFORE: the title at the top, doubled", "ANTES: el título de arriba, doble")]),
        (722, 766, [(14, (120, 220, 140), "NOW: the title at the top, once", "AHORA: el título de arriba, una sola vez")]),
    ]),
    "depth-edges.png": (22, [
        (0, 44, [(10, (240, 110, 110), "BEFORE: where the map said the ship ends", "ANTES: donde el mapa decía que acaba la nave"),
                 (752, (120, 220, 140), "NOW: the cut sits on the edge of the picture", "AHORA: el corte, sobre el borde de la imagen")]),
    ]),
    "depth-map.png": (22, [
        (0, 40, [(10, (225, 225, 230), "video frame", "cuadro del vídeo"),
                 (826, (225, 225, 230), "depth map from the network (white = near)", "mapa de profundidad de la red (blanco = cerca)")]),
    ]),
    # (v1.12) the depth debug view: the ship's frame and what Ctrl+Shift+9 shows
    # in the separate viewer (tools/prueba-aparte.sh with ODYSSEYVK_VER_PROFUNDIDAD=1 and --dump)
    "depth-debug.png": (22, [
        (0, 40, [(10, (225, 225, 230), "video frame", "cuadro del vídeo"),
                 (826, (225, 225, 230), "Ctrl+Shift+9: orange = saliency · cyan = screen plane",
                  "Ctrl+Mayús+9: naranja = saliencia · cian = plano de la pantalla")]),
    ]),
    "subject-plane.png": (15, [
        (0, 22, [(6, (225, 225, 230), "before: edges + centre", "antes: bordes + centro"),
                 (486, (225, 225, 230), "now: saliency, like Samsung's Hub", "ahora: saliencia, como el Hub de Samsung")]),
    ]),
}

def rotulos():
    fuente = os.path.join(RAIZ, "docs", "img", "fuente")
    for nombre, (tam, franjas) in ROTULOS.items():
        origen = os.path.join(fuente, nombre)
        if not os.path.exists(origen):   # the first time: the one in docs/img becomes the source
            os.makedirs(fuente, exist_ok=True)
            shutil.copy(os.path.join(RAIZ, "docs", "img", nombre), origen)
        for k, destino in ((2, os.path.join(RAIZ, "docs", "img")), (3, os.path.join(RAIZ, "docs", "img", "es"))):
            im = Image.open(origen).convert("RGB")
            d = ImageDraw.Draw(im)
            f = ImageFont.truetype(FUENTE, tam)
            bg = im.getpixel((im.width - 3, 2))
            for y0, y1, textos in franjas:
                d.rectangle((0, y0, im.width, y1), fill=bg)
                for t in textos:
                    x, color = t[0], t[1]
                    d.text((x, (y0 + y1) // 2), t[k], font=f, fill=color, anchor="lm")
            guarda(im, os.path.join(destino, nombre))

if __name__ == "__main__":
    for lengua, destino in (("en", os.path.join(RAIZ, "docs", "img")), ("es", os.path.join(RAIZ, "docs", "img", "es"))):
        print(lengua)
        interfaz(lengua, destino)
    rotulos()
