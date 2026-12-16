"""Offline checks for the stereo output boundary. No display or game required.

Run with Python, NumPy, Pillow, FFmpeg, and FFprobe. Pass the project's
samples/sbs_test.mp4 as the only argument to include the local transport test.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import numpy as np
from check_sbs import analyze


def check(condition, message):
    if not condition:
        raise ValueError(message)


def pack(left, right, layout, swap=False):
    """Reference for equal, synchronous views. Average samples only WITHIN an eye.

    The reference uses uint8 planes and arithmetic averaging to test coordinates.
    A renderer should filter colour in linear light and preserve its transfer curve.
    """
    check(left.shape == right.shape and left.ndim in (2, 3), "Mismatched views")
    check(left.dtype == right.dtype == np.uint8, "Only 8-bit planes in this test")
    check(layout in ("half", "full") and min(left.shape[:2]) > 0, "Bad layout")
    pair = (right, left) if swap else (left, right)
    if layout == "half":
        check(left.shape[1] % 2 == 0, "An odd view cannot be split exactly in half")
        pair = tuple(((eye[:, ::2].astype(np.uint16) + eye[:, 1::2] + 1) // 2).astype(np.uint8)
                     for eye in pair)
    return np.concatenate(pair, axis=1)


def split(raw):
    check(raw.shape[1] % 2 == 0, "Incomplete pair")
    return np.hsplit(raw, 2)


def geometry():
    runs = []
    for w, h in ((1920, 1080), (3840, 2160)):
        # Distinct values per eye and per column expose swapped eyes and bad seams.
        l = np.broadcast_to((np.arange(w) % 61).astype('u1'), (h, w))
        r = np.broadcast_to((192 + np.arange(w) % 61).astype('u1'), (h, w))
        for layout in ("half", "full"):
            for swap in (False, True):
                raw = pack(l, r, layout, swap)
                a, b = split(raw)
                if swap:
                    a, b = b, a
                check(raw.shape == (h, w if layout == "half" else 2*w), "Bad dimensions")
                check(a.max() < 61 and b.min() >= 192, "An eye crossed the seam")
                for view, src in ((a, l), (b, r)):
                    wanted = src if layout == "full" else np.ceil(
                        src.reshape(h, w//2, 2).mean(axis=2, dtype=np.float32)).astype('u1')
                    check(np.array_equal(view, wanted), "Wrong samples")
                runs.append(dict(layout=layout, swap=swap, input_eye=[w,h],
                                 output=[raw.shape[1],h], eye=[a.shape[1],h]))
    return runs


def depth_direction():
    # Uniform patches after the viewer's spatial filters. This checks ordering
    # only, not the perceptual strength of an arbitrary depth bias or convergence.
    proximity = np.arange(256, dtype=np.float64) / 255
    distance = 2 / np.maximum(proximity, 2 / 1000)
    reversed_z = (1000-distance)/(1000 + distance*999)
    near = 0.125/7.5
    outputs = {}
    for mode, raw in enumerate((reversed_z, 1-reversed_z)):
        distance_fx = near/(1-(1-near)*raw)
        correct = bool(np.all(np.diff(distance_fx) < 0))
        check(correct == (mode == 1), "Unexpected depth convention")
        outputs[str(mode)] = dict(near_is_closer=correct, sky=float(distance_fx[0]),
                                  nearest=float(distance_fx[-1]))
    return outputs


def sample(path):
    meta = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
        "stream=width,height", "-of", "json", str(path)]))["streams"][0]
    w, h = meta['width'], meta['height']
    check((w, h) == (1920, 540), "This transport fixture expects the 1920x540 sample")
    # Decode eight frames once. Avoid resizing across the packed centre line.
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-threads", "2", "-i", str(path), "-vf", "fps=1",
        "-frames:v", "8", "-pix_fmt", "gray", "-f", "rawvideo", "pipe:1"])
    frames = np.frombuffer(raw, dtype='u1').reshape((8,h,w))
    rows = []
    for i, f in enumerate(frames):
        l, r = split(f)
        check(np.array_equal(pack(l, r, "full"), f), "Full SBS luma changed")
        a, b = split(pack(l, r, "half"))
        check(np.array_equal(pack(b, a, "full", swap=True), np.hstack([a, b])), "Swap mismatch")
        # A routing fixture need not have enough shared texture for stereo detection.
        row = analyze(a[::2], b[::2])
        rows.append(dict(index=i,full_luma_roundtrip=True,**row))
    return dict(sample_sha256=hashlib.sha256(path.read_bytes()).hexdigest(), frames=rows)


if __name__ == "__main__":
    report = dict(geometry=geometry(), depth_map=depth_direction())
    if len(sys.argv)>1:
        report["transport"] = sample(Path(sys.argv[1]))
    print(json.dumps(report, indent=2))
