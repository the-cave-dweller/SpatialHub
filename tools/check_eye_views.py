"""check_eye_views.py - how much of each eye's image a woven frame lets into the other eye, by the lens's model (weave.h). CPU only.

  tools/prueba-aparte.sh ODYSSEYVK_UN_OJO=1 -- --sbs --sin-suavizado --sin-interfaz --siempre --filtro 10 --segundos 4 --dump /tmp/uno
  python3 tools/check_eye_views.py /tmp/uno-trama-vulkan.png [X Y Z of the eye in cm: 0 8.3916 65.1113] [--either: whichever eye is the white one]

The one-eye pattern gives one eye white and the other black. In each of nine zones of the screen it adds up the subpixels that eye sees
through the lens (within 0.185 cycles of its window). It says what the weave writes, not what the panel lets through. Exit 1 = more
than 3 % in some zone (measured: 0.6 % at most in 1.63, 85 % in 1.62 with the ramps that were tuned by eye)."""
import re
import sys
import numpy as np
from PIL import Image

W, H, PX = 3840, 2160, 0.01554
src = re.search(r"struct LensField \{(.*?)\n\};", open("src/weave.h").read(), re.S).group(1)
num = lambda k: float(re.search(r"double %s = ([0-9.]+)" % k, src).group(1))
C00 = [float(x) for x in re.search(r"c00\[3\] = \{([^}]*)\}", src).group(1).split(",")]
kx, ky, slant, ez0, fx, optz = (num(k) for k in ("kx", "ky", "slant", "ezEffRef", "fxOverFy", "optZ"))
x, y, z = (float(v) for v in sys.argv[2:5]) if len(sys.argv) > 4 and not sys.argv[2].startswith("--") else (0.0, 8.3916, 65.1113)
X, Y = np.meshgrid(np.arange(W) + 0.5, np.arange(H) + 0.5)
corr = lambda n: np.asarray(Image.open("calib/3DStackCorrection_%s.png" % n).convert("L").resize((W, H), Image.BILINEAR)).astype(float) / 255
dx, dy = x / PX + W / 2 - X, y / PX - Y
v2y = (dx + slant * dy) * PX / z
v3 = np.hypot(dx, dy) * PX / (z * ez0 / optz)
phase = fx * v2y / np.sqrt(1 + v3 * v3) - 2 * v2y * (corr("B") - 0.5) + corr("A") + kx * X + ky * Y - 0.25
frame = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float) / 255
worst = 0.0
for r in range(3):
    out = []
    for c in range(3):
        box = np.s_[r * H // 3:(r + 1) * H // 3, c * W // 3:(c + 1) * W // 3]
        seen = []
        for centre in (0.0, 0.5):
            vals = [frame[box][..., ch][np.abs((phase[box] + C00[ch] - centre + 0.5) % 1 - 0.5) < 0.185] for ch in range(3)]
            seen.append(np.concatenate(vals).mean())
        leak = float(seen[0] + 1 - seen[1]) / 2      # the pattern is white in the window of the half cycle (the right eye's)
        leak = min(leak, 1 - leak) if "--either" in sys.argv else leak
        worst = max(worst, leak)
        out.append("%5.1f %%" % (100 * leak))
    print(("top   ", "middle", "bottom")[r], " ".join(out))
print("worst zone %.1f %% of the light in the wrong eye" % (100 * worst))
sys.exit(1 if worst > 0.03 else 0)
