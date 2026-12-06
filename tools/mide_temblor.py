# mide_temblor.py — how much a video's depth map moves depending on how many maps per second are computed (v0.70).
# Input: two folders per clip with the -mapa.pgm `spatialhub depthmap` leaves over the frames f001.png ... f150.png of a 25
# frames per second video:
#   FOLDER/sec/<clip>-A  one in every four frames, with ODYSSEYVK_PASO_FIJO=0.16  (~6 maps/s)
#   FOLDER/sec/<clip>-B  all the frames,           with ODYSSEYVK_PASO_FIJO=0.04  (25 maps/s)
# (the frames are taken out with ffmpeg and both `mapa` runs go WITHOUT --separate: they are consecutive frames.)
# Output, in screen pixels per second (27.2 px per map unit): everything the map moves, what is in excess of the net
# change, and the back-and-forths (changes that undo themselves): that is the trembling.
#   python3 tools/mide_temblor.py FOLDER
# Measured on 25 Nov with mde_large: ship 0.34 -> 0.86 px/s of back-and-forths, globe 0.32 -> 0.76.
import sys, glob, os, re
import numpy as np
from PIL import Image
S=sys.argv[1]; G=27.2   # px per map unit (relief 1.2 · output 50)
def serie(d):
    """maps placed on their video frame (25 per second), holding the last one"""
    ms={int(re.search(r"f(\d+)-mapa", f).group(1)): np.asarray(Image.open(f)).astype(np.float32)/255 for f in glob.glob(f"{d}/*-mapa.pgm")}
    out=[]; ult=None
    for i in range(1,151):
        if i in ms: ult=ms[i]
        out.append(ult)
    return out, len(ms)
def medidas(seq, desde=38):   # the start is discarded (1.5 s)
    seq=seq[desde:]; dur=len(seq)/25.0
    pasos=[np.abs(b-a) for a,b in zip(seq,seq[1:])]
    camino=sum(p.mean() for p in pasos)                      # everything the map moves
    neto=np.abs(seq[-1]-seq[0]).mean()                       # what really changed from beginning to end
    # back-and-forths: changes that undo themselves (opposite sign to the previous non-zero change)
    vaiven=0.0; prev=None
    for a,b in zip(seq,seq[1:]):
        d=b-a
        if prev is not None:
            m=(d*prev)<0; vaiven+=np.abs(d[m]).sum()/d.size
        nz=d!=0
        prev=np.where(nz,d,prev) if prev is not None else d
    saltos=[p.mean() for p in pasos if p.max()>0]
    return camino/dur*G, (camino-neto)/dur*G, vaiven/dur*G, np.mean(saltos)*G if saltos else 0, len(saltos)/dur
print(f"{'':26s} {'mapas/s':>8s} {'movimiento':>11s} {'sobrante':>9s} {'vaivenes':>9s} {'salto medio':>12s}")
print(f"{'':26s} {'':>8s} {'px/s':>11s} {'px/s':>9s} {'px/s':>9s} {'px por mapa':>12s}")
for c,nom in (("voy","nave (escena lenta)"),("core","globo (animacion)")):
    for r,et in (("A","antes: ~6 mapas/s"),("B","ahora: 25 mapas/s")):
        seq,n=serie(f"{S}/sec/{c}-{r}")
        cam,sob,vai,salto,rate=medidas(seq)
        print(f"{nom[:12]:12s} {et:18s} {rate:6.1f} {cam:11.3f} {sob:9.3f} {vai:9.3f} {salto:12.4f}")
