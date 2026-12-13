#!/usr/bin/env python3
# Matches each received frame's decoded number with the producer's present of that number.
import re, sys, statistics as st
log = sys.argv[1]
prod = {}
for l in open(f"{log}/producer.log"):
    m = re.match(r"frame (\d+) present ([\d.]+)", l)
    if m: prod[int(m[1])] = float(m[2])
first, last = min(prod.values()), max(prod.values())
for kind in ("sink", "watched"):
    rows = []
    for l in open(f"{log}/sink.log"):
        m = re.search(kind + r" (?:body [0-9a-f]+ )?frame (\d+) image \d+ presented ([\d.]+) readback ([\d.]+) ms code (-?\d+)", l)
        if m: rows.append((float(m[2]), float(m[3]), int(m[4])))
    if not rows: continue
    # steady part: drop the first and last 3 s
    rows = [r for r in rows if first + 3 < r[0] < last - 3]
    lat = [(t - prod[c]) * 1e3 for t, rb, c in rows if c in prod]
    full = [(t - prod[c]) * 1e3 + rb for t, rb, c in rows if c in prod]
    codes = [c for t, rb, c in rows if c in prod]
    span = rows[-1][0] - rows[0][0]
    gaps = [(b[0] - a[0]) * 1e3 for a, b in zip(rows, rows[1:])]
    produced = sum(1 for t in prod.values() if rows[0][0] <= t <= rows[-1][0])
    q = lambda v, p: sorted(v)[min(len(v) - 1, int(p * len(v)))]
    print(f"{kind}: {len(rows)} frames in {span:.1f} s = {len(rows)/span:.1f} fps of {produced/span:.1f} produced; "
          f"unique numbers {len(set(codes))}, undecoded {sum(1 for r in rows if r[2] not in prod)}")
    print(f"  producer present -> layer present: median {st.median(lat):.1f} ms, p10 {q(lat,.1):.1f}, p90 {q(lat,.9):.1f}, max {max(lat):.1f}")
    print(f"  ... + readback to host: median {st.median(full):.1f} ms, p90 {q(full,.9):.1f}")
    print(f"  interval between frames: median {st.median(gaps):.1f} ms, p90 {q(gaps,.9):.1f}, max {max(gaps):.1f}")
