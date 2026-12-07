#!/usr/bin/env python3
"""Fail if an STL, printed as exported, has an overhang that needs support.

A facet is an overhang when it faces down, starts above the first layer (z > 0.3 mm)
and leans more than 45 degrees from vertical. There is no bridge allowance: a part that
passes prints without supports and without bridges.
Usage: overhang.py part.stl [more.stl ...]
"""
import struct
import sys

import numpy as np

FIRST_LAYER = 0.3
MAX_ANGLE = 45.0  # from vertical


def triangles(path):
    data = open(path, "rb").read()
    if data[:5] == b"solid" and b"facet" in data[:400]:
        v = [float(t) for line in data.decode().splitlines() if line.strip().startswith("vertex")
             for t in line.split()[1:4]]
        return np.array(v).reshape(-1, 3, 3)
    n = struct.unpack("<I", data[80:84])[0]
    rec = np.frombuffer(data, dtype=np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")]), count=n, offset=84)
    return rec["v"].reshape(-1, 3, 3).astype(float)


def overhangs(tri):
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    area2 = np.linalg.norm(n, axis=1)
    keep = area2 > 1e-9
    nz = np.zeros(len(tri))
    nz[keep] = n[keep, 2] / area2[keep]
    # downward normal more than MAX_ANGLE off horizontal means the face leans more than MAX_ANGLE from vertical
    steep = -nz > np.sin(np.radians(MAX_ANGLE)) + 1e-4
    above = tri[:, :, 2].min(axis=1) > tri[:, :, 2].min() + FIRST_LAYER
    bad = keep & steep & above
    return tri[bad], area2[bad].sum() / 2


def main(paths):
    fail = 0
    for p in paths:
        bad, area = overhangs(triangles(p))
        if len(bad):
            fail = 1
            z = sorted({round(float(t[:, 2].min()), 2) for t in bad})
            lo, hi = bad.reshape(-1, 3).min(axis=0), bad.reshape(-1, 3).max(axis=0)
            print(f"FAIL  {p}: {len(bad)} overhang facets, {area:.0f} mm^2, at z = {z}, "
                  f"x {lo[0]:.1f}..{hi[0]:.1f}, y {lo[1]:.1f}..{hi[1]:.1f}")
        else:
            print(f"ok    {p}: no overhang over {MAX_ANGLE:.0f} degrees above z = {FIRST_LAYER} mm")
    return fail


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
