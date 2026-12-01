#!/usr/bin/env python3
"""portador_windows.py — the Windows estimator (rueda_blanco.py) run here, on our PNGs.

It serves to compare like with like: Windows measured its weave with a band at
(kx, ky) = (0.4501, -0.1607) cycles/pixel, radius 0.045, annular floor 0.14-0.26, 512x512
blocks with a Hanning window. This script replicates that exactly and adds the controls the
round's rules ask for:

  * angular control : the same band turned +-10 degrees
  * period control  : the same band moved 0.05 cycles/px in x and in y
  * channel : luminance, G-R and B-G (that is how Windows measured it)
  * free peak : where the peak really falls, with its uncertainty (mean and deviation of the blocks)

Use:
    python3 tools/portador_windows.py PNG [PNG...]
"""
import sys

import numpy as np
from PIL import Image

# ---- what Windows declared (round 2/3) ----
KX, KY = 0.4501, -0.1607
L = 512
BLOQUES = [(960, 540), (1900, 540), (960, 1400), (1900, 1400)]
PISO = (0.14, 0.26)
RADIO = 0.045


def bloques_de(img):
    """Cuts the same four 512 blocks the Windows script cuts."""
    for x0, y0 in BLOQUES:
        if x0 + L > img.shape[1] or y0 + L > img.shape[0]:
            continue
        yield img[y0:y0 + L, x0:x0 + L]


def espectro(rec):
    w = np.hanning(L)
    return np.abs(np.fft.fftshift(np.fft.fft2(rec * w[:, None] * w[None, :])))


def ejes():
    e = np.arange(-L // 2, L // 2, dtype=np.float64) / L
    return e[None, :], e[:, None]


def en_banda(v, fx0, fy0, radio=RADIO):
    fx, fy = ejes()
    r = np.hypot(fx - fx0, fy - fy0)
    banda = v[r < radio]
    piso = v[(r > PISO[0]) & (r < PISO[1])]
    if banda.size == 0 or piso.size == 0:
        return None, None
    return float(banda.max()), float(np.median(piso))


def fuerza(v, fx0, fy0, radio=RADIO):
    a, p = en_banda(v, fx0, fy0, radio)
    if a is None or p is None or p <= 0:
      return None, None
    return a / p, a


def pico_libre(v):
    """Strongest peak in the area of interest (|fx| between 0.30 and 0.60), with centre of mass."""
    fx, fy = ejes()
    m = (np.abs(fx) > 0.30) & (np.abs(fx) < 0.62) & (np.abs(fy) > 0.05) & (np.abs(fy) < 0.30)
    if not m.any():
        return None
    idx = np.argmax(np.where(m, v, -1.0))
    iy, ix = np.unravel_index(idx, v.shape)
    # centre of mass over a cross of +-3 cells, only to refine
    def refine(vals, pos):
        a, b = max(0, pos - 3), min(len(vals), pos + 4)
        seg = vals[a:b]
        if seg.sum() <= 0:
            return pos
        return float(np.average(np.arange(a, b), weights=seg))
    e = np.arange(-L // 2, L // 2, dtype=np.float64) / L
    cx = e[0] + refine(v[iy, :], ix) * (e[1] - e[0])
    cy = e[0] + refine(v[:, ix], iy) * (e[1] - e[0])
    return cx, cy


def canales(rgb):
    """Luminance, G-R and B-G, as Windows measured them."""
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    return {
        "luminancia": 0.2126 * r + 0.7152 * g + 0.0722 * b,
        "G-R": g - r,
        "B-G": b - g,
    }


def angulo_deg(fx, fy):
    return float(np.degrees(np.arctan2(fy, fx)))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    for ruta in sys.argv[1:]:
        im = np.asarray(Image.open(ruta).convert("RGB"), dtype=np.float64)
        print("\n=== %s (%dx%d) ===" % (ruta, im.shape[1], im.shape[0]))
        for nombre, plan in canales(im).items():
            vs = [espectro(rec) for rec in bloques_de(plan)]
            if not vs:
                print("  %s: los bloques de Windows no caben en el PNG" % nombre)
                continue

            def prom(fn):
                val = [fn(v)[0] for v in vs]
                val = [x for x in val if x is not None]
                if not val:
                    return None, None
                return float(np.mean(val)), float(np.std(val))

            f_win, f_std = prom(lambda v: fuerza(v, KX, KY))
            amps = [en_banda(v, KX, KY)[0] for v in vs]
            amps = [a for a in amps if a is not None]
            a_win = float(np.mean(amps)) if amps else None
            f_ang1, _ = prom(lambda v: fuerza(v, KX * np.cos(np.radians(10)) - KY * np.sin(np.radians(10)),
                                              KX * np.sin(np.radians(10)) + KY * np.cos(np.radians(10))))
            f_ang2, _ = prom(lambda v: fuerza(v, KX * np.cos(np.radians(-10)) - KY * np.sin(np.radians(-10)),
                                              KX * np.sin(np.radians(-10)) + KY * np.cos(np.radians(-10))))
            f_dx, _ = prom(lambda v: fuerza(v, KX + 0.05, KY))
            f_dy, _ = prom(lambda v: fuerza(v, KX, KY + 0.05))
            f_esp, _ = prom(lambda v: fuerza(v, KX, KY, 0.010))
            kss, kys = [], []
            for v in vs:
                p = pico_libre(v)
                if p:
                    kss.append(abs(p[0]))
                    kys.append(p[1])
            txt = "  %-11s fuerza(banda Windows) = %6.1f +- %-5.2f amplitud = %6.2f niveles"
            if f_win is None:
                print("  %s: sin banda" % nombre)
                continue
            print(txt % (nombre, f_win, f_std, a_win if a_win is not None else float("nan")))
            print("              controles: angular +-10g = %5.1f / %5.1f · movida x+0,05 = %5.1f · movida y+0,05 = %5.1f"
                  % (f_ang1 or 0.0, f_ang2 or 0.0, f_dx or 0.0, f_dy or 0.0))
            print("              banda angosta (radio 0,010) = %6.1f" % (f_esp or 0.0))
            if kss:
                print("              pico libre kx = %.4f +- %.4f  ky = %+.4f +- %.4f  angulo = %+.1f grad"
                      % (np.mean(kss), np.std(kss), np.mean(kys), np.std(kys),
                         np.mean([angulo_deg(kx, ky) if kx > 0 else angulo_deg(-kx, -ky) for kx, ky in zip(kss, kys)])))
                print("              periodo horizontal = %.4f px de panel = %.5f mm"
                      % (1.0 / np.mean(kss), 0.1554 / np.mean(kss)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
