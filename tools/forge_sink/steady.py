#!/usr/bin/env python3
# Steady state after the model is up (from FROM seconds): produced and received rates, latency of edited frames.
import re, sys, statistics as st
L, frm = sys.argv[1], float(sys.argv[2]); raw = '40e521d0f5c98c2b'
prod = {}
for l in open(L + '/producer.log'):
    m = re.match(r"frame (\d+) present ([\d.]+)", l)
    if m: prod[int(m[1])] = float(m[2])
t0 = min(prod.values()); tend = max(prod.values()) - 2
rows = []
for l in open(L + '/sink.log'):
    m = re.search(r"(sink|watched) body ([0-9a-f]+) frame \d+ image \d+ presented ([\d.]+) readback ([\d.]+) ms code (-?\d+)", l)
    if m and m[2] != raw and int(m[5]) in prod and t0 + frm <= float(m[3]) <= tend:
        rows.append((float(m[3]), float(m[4]), int(m[5])))
span = rows[-1][0] - rows[0][0]
produced = sum(1 for t in prod.values() if rows[0][0] <= t <= rows[-1][0])
lat = [(t - prod[c]) * 1e3 for t, rb, c in rows]
gaps = [(b[0] - a[0]) * 1e3 for a, b in zip(rows, rows[1:])]
q = lambda v, p: sorted(v)[min(len(v) - 1, int(p * len(v)))]
print(f"game {produced/span:.1f} fps; edited frames received {len(rows)/span:.1f} fps ({len(rows)} in {span:.0f} s)")
print(f"game present -> frame in our layer: median {st.median(lat):.1f} ms, p10 {q(lat,.1):.1f}, p90 {q(lat,.9):.1f}, max {max(lat):.1f}")
print(f"interval: median {st.median(gaps):.1f} ms, p90 {q(gaps,.9):.1f}, max {max(gaps):.1f}")
