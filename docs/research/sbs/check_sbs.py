"""Check side-by-side game captures offline with Python, NumPy and Pillow.

Run with three or more different in-game frames. Crop decorations at capture
time. All distances are in pixels at the analysis scale. A positive result
only demonstrates stereo-like geometry. It cannot identify the renderer or
distinguish native views from a good depth reconstruction.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

def analyze(left, right):
    # A patch must have texture in both axes. A single edge gives ambiguous
    # horizontal matches, especially in menus and letterboxed videos.
    left, right = [np.asarray(a, np.float32) for a in (left, right)]
    if left.shape != right.shape or left.ndim != 2 or min(left.shape) < 100:
        raise ValueError("Expected equal grayscale views, at least 100 pixels per axis")
    h, w = left.shape
    r, dx, dy = 6, max(12, round(w * .065)), max(3, round(h * .014))
    margin_x, margin_y = dx + r, dy + r
    similarity = float(np.abs(left-right).mean())
    matches = []
    checked = 0
    for y in np.linspace(margin_y, h-margin_y-1, 12, dtype=int):
        for x in np.linspace(margin_x, w-margin_x-1, 18, dtype=int):
            patch = left[y-r:y+r+1, x-r:x+r+1]
            if patch.std() < 6 or min(np.abs(a).mean() for a in np.gradient(patch)) < 1.3:
                continue
            checked += 1
            search = right[y-margin_y:y+margin_y+1, x-margin_x:x+margin_x+1]
            candidates = np.lib.stride_tricks.sliding_window_view(search, patch.shape)
            # Normalised correlation handles modest brightness differences.
            samples = candidates - candidates.mean(axis=(-2,-1), keepdims=True)
            ref = patch - patch.mean()
            top = (samples * ref).sum(axis=(-2,-1))
            norm = np.sqrt((ref * ref).sum() * (samples * samples).sum(axis=(-2,-1)))
            scores = top / np.maximum(norm, 1e-5)
            j, i = np.unravel_index(scores.argmax(), scores.shape)
            best = float(scores[j,i])
            if best < .83:
                continue
            # A second distinct good match is ambiguous, e.g. repeated UI text.
            scores[max(0,j-2):j+3,max(0,i-2):i+3] = -1
            if best - scores.max() < .055:
                continue
            matches.append((int(i-dx), int(j-dy), int(x*4//w), int(y*4//h)))
    result = dict(size=[w,h], mean_abs_difference=round(similarity,2),
                  textured=checked, matched=len(matches), verdict="inconclusive")
    if similarity < 1.2:
        return dict(result, verdict="near-identical")
    if len(matches) < max(18, checked*.22):
        return result
    # Rectified views should line up vertically but differ horizontally
    # by an amount that varies with depth. Exclude a single translated copy.
    aligned = [m for m in matches if abs(m[1]) <= 1]
    result['aligned'] = len(aligned)
    if len(aligned) < max(16, len(matches)*.84):
        return result
    xs = np.array([m[0] for m in aligned])
    distant = [m for m in aligned if abs(m[0]) >= 2]
    spread = float(np.percentile(xs,90)-np.percentile(xs,10))
    bands = len(set((m[2],m[3]) for m in distant))
    result.update(horizontal_spread=round(spread,2), shifted=len(distant), shifted_regions=bands)
    if spread < 1.75:
        result['verdict'] = 'flat-or-uniform-shift'
    elif len(distant) >= max(10, len(aligned)*.18) and bands >= 4:
        result['verdict'] = 'stereo-like'
    return result

def read_pair(path):
    with Image.open(path) as im:
        w, h = im.size
        if w%2 or w < 200 or h < 100:
            raise ValueError("Expected an even width and two usable halves")
        # Keep original aspect ratio in both halves. Only the measurement
        # arrays are sampled at lower resolution. Source files are read-only.
        scale = min(1, 480 / (w//2), 400 / h)
        size = round(w/2*scale), round(h*scale)
        return tuple(np.asarray(im.crop((x,0,x+w//2,h)).convert('L').resize(
            size, Image.Resampling.LANCZOS), np.float32) for x in (0,w//2))

def self_test():
    rng = np.random.default_rng(132)
    view = rng.integers(0,256,(200,320),dtype=np.uint8)
    varying = np.vstack([np.roll(row, shift, axis=1)
                          for row, shift in zip(np.vsplit(view,4),(-6,0,3,8))])
    cases = [
        (view, 'near-identical'),
        (np.roll(view,5,axis=1), 'flat-or-uniform-shift'),
        (np.roll(varying,3,axis=0), 'inconclusive'),
        (rng.integers(0,256,view.shape,dtype=np.uint8), 'inconclusive'),
        (varying, 'stereo-like'),
    ]
    for other, expected in cases:
        result = analyze(view, other)
        if result['verdict'] != expected:
            raise RuntimeError(result)
        print(json.dumps(result))

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('images', nargs='*', type=Path)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        self_test()
    if not args.self_test and not args.images:
        parser.error('Supply a capture or --self-test')
    selected = []
    for frame, path in enumerate(args.images, start=1):
        left, right = read_pair(path)
        result = analyze(left, right)
        if selected and left.shape != selected[0].shape:
            raise ValueError("Keep one capture size throughout each run")
        # An A/B/A sequence still has only two distinct samples. Stop storing
        # reference views after three independent candidates meet the threshold.
        if (len(selected) < 3 and result['verdict'] == 'stereo-like'
                and all(np.abs(left - ref).mean() >= 2.0 for ref in selected)):
            selected.append(left)
        print(json.dumps(dict(frame=frame, **result)))
    if args.images:
        print(json.dumps(dict(distinct_positive_samples_capped_at_3=len(selected),
                              review_stereo_candidate=len(selected) >= 3)))
