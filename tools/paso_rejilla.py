#!/usr/bin/python3
"""Measures the PITCH of the grid written in a frame (our 3840x2160 PNG dump or a photo of the Windows
panel) and how far it is out of tune with the lens's pitch.

Why a direct FFT and not the block estimator of tools/portador_windows.py: the estimator fits a line per
block and, when the phase ramp is slightly moved, jumps to another peak and reports false slants (it said
-9.7 degrees with pitch 0.995 and with ramp -0.00277, when the FFT shows -19.4 and -19.6). The FFT with a
Hanning window and centroid refinement over a large crop does not get confused.

What matters is not the period itself, it is the DIFFERENCE with the lens's: the distance at which our
grid and the panel's coincide again (the beat) comes from there. A deviation of 0.6 % gives a beat of some
350 px = 5.5 cm: those huge bands.

Use:
  paso_rejilla.py FRAME.png [FRAME2.png ...]
  paso_rejilla.py --objetivo 0.4501 FRAME.png     (to change the target)

Default target: kx = 0.4501 (period 2.2217 px = 0.34530 mm), the value tools/portador_windows.py measures
on the Windows converter's native photos.
"""
import sys
import numpy as np
from PIL import Image

PANEL_MM = 0.1554          # pixel pitch of the G90XF at 3840x2160
KH, KV = 0.4501, -0.1607   # carrier the Windows converter writes (measured on a photo)
RECORTE = 512
BLOQUES = ((1900, 1000), (2600, 1000), (2600, 1500))   # inside the right half (green)


def espectro(im, canal, recorte=RECORTE, bloques=BLOQUES):
    """Accumulated modulus spectrum of several crops, with a Hanning window."""
    tot = None
    for x0, y0 in bloques:
        a = im[y0:y0 + recorte, x0:x0 + recorte, canal].astype(np.float64)
        a = a - a.mean()
        w = np.hanning(recorte)
        f = np.fft.fftshift(np.abs(np.fft.fft2(a * w[:, None] * w[None, :])))
        tot = f if tot is None else tot + f
    fr = np.fft.fftshift(np.fft.fftfreq(recorte))
    return tot, fr


def recorte_de(tot):
    return tot.shape[0]


def pico(tot, fr, kh, kv, buscar=0.025, vecindad=3):
    """Peak nearest to (kh, kv), refined by energy centroid."""
    kx, ky = np.meshgrid(fr, fr)
    m = (np.abs(kx - kh) < buscar) & (np.abs(ky - kv) < buscar)
    f = np.where(m, tot, 0.0)
    i, j = np.unravel_index(np.argmax(f), f.shape)
    s = (slice(max(0, i - vecindad), i + vecindad + 1), slice(max(0, j - vecindad), j + vecindad + 1))
    sub = tot[s]
    p = sub / sub.sum()
    cx, cy = float((kx[s] * p).sum()), float((ky[s] * p).sum())
    banda = (np.hypot(kx, ky) > 0.30) & (np.hypot(kx, ky) < 0.62)
    piso = float(np.median(tot[banda]))
    # energy in a circle of fixed radius around the refined centre: that way the number does not depend on
    # whether the peak falls right on an FFT bin or between two (with the fixed box of bins the moved pitch
    # seemed to lose 25 % of its strength, and it was only the window's leakage)
    radio = 4.0 / recorte_de(tot)
    d = np.hypot(kx - cx, ky - cy)
    dentro = int((d <= radio).sum())
    fuera = int(((d > 2.0 * radio) & (d <= 4.0 * radio)).sum())
    media_pico = float(tot[d <= radio].sum()) / max(1, dentro)
    media_fondo = float(tot[(d > 2.0 * radio) & (d <= 4.0 * radio)].sum()) / max(1, fuera)
    return cx, cy, media_pico / max(media_fondo, piso), piso


def mide(ruta, kh=KH, kv=KV):
    im = np.asarray(Image.open(ruta).convert("RGB"), np.float64)
    h, w = im.shape[:2]
    fila = {"ruta": ruta, "ancho": w, "alto": h}
    escalas = []
    for nombre, canal in (("rojo", 0), ("verde", 1)):
        tot, fr = espectro(im, canal)
        cx, cy, fuerza, piso = pico(tot, fr, kh, kv)
        if abs(cx) < 0.15:                       # flat channel: there is no carrier in that channel
            fila[nombre] = None
            continue
        fila[nombre] = (cx, cy, fuerza)
        escalas.append(abs(cx))
    if escalas:
        fila["escala_px_panel_por_px_imagen"] = None   # set by the photos' one, see the note below
    return fila


def informa(f, kh, kv, etiqueta=""):
    print(f"== {f['ruta']}  {f['ancho']}x{f['alto']} {etiqueta}")
    for nombre in ("rojo", "verde"):
        r = f.get(nombre)
        if r is None:
            print(f"   {nombre}: sin porteadora (canal plano en este cuadro)")
            continue
        cx, cy, fuerza = r
        per = 1.0 / abs(cx)
        ang = np.degrees(np.arctan2(cy, cx))
        dk = kh - cx
        batido = 1.0 / abs(dk) if abs(dk) > 1e-6 else float("inf")
        print(f"   {nombre}: kx {cx:+.4f}  ky {cy:+.4f}  angulo {ang:+.1f} grad")
        print(f"      periodo horizontal {per:.4f} px = {per * PANEL_MM:.5f} mm   fuerza/piso {fuerza:.0f}")
        print(f"      vs blanco {kh:.4f}: faltan {dk:+.4f} -> batido cada {batido:.0f} px = "
              f"{batido * PANEL_MM:.1f} mm")
        print(f"      rampa_x que lo cuadra: {-dk:+.5f} ciclos por pixel de panel")


def main(argv):
    kh, kv = KH, KV
    rutas = []
    i = 0
    while i < len(argv):
        if argv[i] == "--objetivo":
            kh = float(argv[i + 1]); i += 2
        elif argv[i] == "--inclinacion":
            kv = float(argv[i + 1]); i += 2
        else:
            rutas.append(argv[i]); i += 1
    if not rutas:
        print(__doc__)
        return 2
    for r in rutas:
        informa(mide(r), kh, kv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
