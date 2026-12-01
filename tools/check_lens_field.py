"""check_lens_field.py - does the field the Vulkan shader reads have the slopes lensCorner() gives it?

  tools/prueba-aparte.sh ODYSSEYVK_PRUEBA=7 -- --sin-interfaz --siempre --segundos 5 --dump /tmp/pr7
  python3 tools/check_lens_field.py /tmp/pr7-trama-vulkan.png [eye z in cm, 65.1113]

With ODYSSEYVK_LENTE set it has to be set here too.

verifica_weave.py checks the OpenGL path only: this error was in the Vulkan one since v0.7. Exit status 1 = the slopes are not those."""
import os
import sys
import numpy as np
from PIL import Image

PX, FX, SLANT = 0.01554, 5.30512527, 0.2892290216   # LensField's own
if os.environ.get("ODYSSEYVK_LENTE"):              # as lensOfThisUnit()
    pitch, SLANT, d, n = (float(x.replace(",", ".")) for x in os.environ["ODYSSEYVK_LENTE"].split())
    FX = d / (n * pitch / 3.0 * PX)
z = float(sys.argv[2]) if len(sys.argv) > 2 else 65.1113
a = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float) / 255
H, W, _ = a.shape
slope = lambda s: (lambda u: (u[-1] - u[0]) / (len(u) - 1))(np.unwrap(s * 2 * np.pi) / 2 / np.pi)
bad = 0
for c, name, f in ((0, "v2.x", FX), (1, "v2.y", 1.0)):
    for row in (H // 4, H // 2, 3 * H // 4):
        got, want = slope(a[row, :, c]), -f * PX / z
        ok = abs(got - want) < 0.03 * abs(want); bad += not ok
        print("%s along x, row %4d: %+.6f cycles/px, meant %+.6f %s" % (name, row, got, want, "" if ok else "  <-- WRONG"))
    for col in (W // 4, W // 2, 3 * W // 4):
        got, want = slope(a[:, col, c]), -f * SLANT * PX / z
        ok = abs(got - want) < 0.05 * abs(want); bad += not ok
        print("%s along y, col %4d: %+.6f cycles/px, meant %+.6f %s" % (name, col, got, want, "" if ok else "  <-- WRONG"))
sys.exit(1 if bad else 0)
