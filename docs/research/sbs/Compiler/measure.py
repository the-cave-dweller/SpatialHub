"""Measure synthetic raw SBS outputs. All offsets are right minus left in half-image pixels."""
import json
from pathlib import Path
import sys
import numpy as np

def shifts(left, right):
    # Float subpixel refinement of the best horizontal correlation peak.
    h, w = left.shape
    results = []
    for plane in range(4):
        section = slice(plane*h//4 + h//16, (plane+1)*h//4 - h//16, 6)
        left_sample = left[section, 64:-64].astype(float)
        left_sample -= left_sample.mean()
        values = []
        for dx in range(-48, 49):
            b = right[section, 64+dx:w-64+dx].astype(float)
            b -= b.mean()
            norm = np.sqrt((left_sample**2).sum()*(b**2).sum())
            values.append((left_sample*b).sum()/max(norm, 1.e-8))
        j = int(np.argmax(values))
        if not 0 < j < len(values)-1:
            raise ValueError("Best match outside the tested range")
        a, b, c = values[j-1:j+2]
        delta = .5*(a-c)/(a-2*b+c)
        results.append([round(j - 48 + delta, 3), round(float(b), 3)])
    return results

def measure(path):
    w = int(path.stem.split('-')[0])
    h = w*9//16
    pixels = np.fromfile(path, np.uint8).reshape(h, w, 4)
    mono = pixels[:, :, :3].mean(axis=2, dtype=np.float32)
    left, right = np.split(mono, 2, axis=1)
    result = dict(name=path.stem, shift_pixels_and_peak=shifts(left, right))
    if '--check' in sys.argv:
        from check_sbs import analyze
        result['geometry'] = analyze(left, right)
    print(json.dumps(result), flush=True)

if __name__ == '__main__':
    for path in sys.argv[1:]:
        if path != '--check':
            measure(Path(path))
