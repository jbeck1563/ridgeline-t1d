#!/usr/bin/env python3
"""Fail if an STL, printed as exported, has an overhang that needs support.

A facet is an overhang when it faces down, starts above the first layer (z > 0.3 mm)
and leans more than 45 degrees from vertical. The one exception is a short bridge: a flat,
downward-facing patch whose whole extent is at most BRIDGE_MAX in x and in y (the roof of a
small D-hole or blind hole). Any slicer bridges that without support; a longer flat roof fails.
Usage: overhang.py part.stl [more.stl ...]
"""
import struct
import sys

import numpy as np

FIRST_LAYER = 0.3
MAX_ANGLE = 45.0   # from vertical
BRIDGE_MAX = 10.0  # mm, longest flat roof allowed


def triangles(path):
    data = open(path, "rb").read()
    if data[:5] == b"solid" and b"facet" in data[:400]:
        v = [float(t) for line in data.decode().splitlines() if line.strip().startswith("vertex")
             for t in line.split()[1:4]]
        return np.array(v).reshape(-1, 3, 3)
    n = struct.unpack("<I", data[80:84])[0]
    rec = np.frombuffer(data, dtype=np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")]), count=n, offset=84)
    return rec["v"].reshape(-1, 3, 3).astype(float)


def patches(tri):
    """Group triangles that share a vertex into connected patches (union-find)."""
    parent = list(range(len(tri)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    owner = {}
    for i, t in enumerate(tri):
        for v in t:
            k = tuple(np.round(v, 3))
            if k in owner:
                parent[find(i)] = find(owner[k])
            else:
                owner[k] = i
    groups = {}
    for i in range(len(tri)):
        groups.setdefault(find(i), []).append(i)
    return [tri[g] for g in groups.values()]


def overhangs(tri):
    """Return (overhang patches, bridge patches) of the part as printed."""
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    area2 = np.linalg.norm(n, axis=1)
    keep = area2 > 1e-9
    nz = np.zeros(len(tri))
    nz[keep] = n[keep, 2] / area2[keep]
    # downward normal more than MAX_ANGLE off horizontal means the face leans more than MAX_ANGLE from vertical
    steep = -nz > np.sin(np.radians(MAX_ANGLE)) + 1e-4
    above = tri[:, :, 2].min(axis=1) > tri[:, :, 2].min() + FIRST_LAYER
    flat = -nz > 1 - 1e-6
    bad, bridges = [], []
    for p in patches(tri[keep & steep & above & flat]):
        ext = p.reshape(-1, 3).max(axis=0) - p.reshape(-1, 3).min(axis=0)
        (bridges if max(ext[0], ext[1]) <= BRIDGE_MAX else bad).append(p)
    bad += patches(tri[keep & steep & above & ~flat])
    return bad, bridges


def main(paths):
    fail = 0
    for p in paths:
        bad, bridges = overhangs(triangles(p))
        longest = max((float(max(np.ptp(b[:, :, 0]), np.ptp(b[:, :, 1]))) for b in bridges), default=0)
        note = f"; {len(bridges)} short bridges, longest {longest:.1f} mm" if bridges else ""
        if bad:
            fail = 1
            print(f"FAIL  {p}: {len(bad)} overhangs{note}")
            for b in bad:
                lo, hi = b.reshape(-1, 3).min(axis=0), b.reshape(-1, 3).max(axis=0)
                print(f"        z {lo[2]:.2f}..{hi[2]:.2f}, x {lo[0]:.1f}..{hi[0]:.1f}, y {lo[1]:.1f}..{hi[1]:.1f}")
        else:
            print(f"ok    {p}: no overhang over {MAX_ANGLE:.0f} degrees above z = {FIRST_LAYER} mm{note}")
    return fail


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
