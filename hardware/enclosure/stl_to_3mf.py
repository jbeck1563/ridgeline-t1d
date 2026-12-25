#!/usr/bin/env python3
"""Write each STL as a one-object 3MF, in its print orientation, centred on a 256 x 256 mm plate (Bambu P1S).

The STLs from render.sh already have the print face at z = 0, so the 3MF opens in Bambu Studio (or any
slicer) the right way up: no rotating, no "lay on face".
Usage: stl_to_3mf.py out_dir part.stl [more.stl ...]
"""
import os
import sys
import zipfile

import numpy as np

sys.dont_write_bytecode = True  # no __pycache__ in the repo
from overhang import triangles  # noqa: E402

PLATE = 256.0

CONTENT_TYPES = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
</Types>
"""
RELS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>
"""


def model_xml(name, tri):
    v, idx = np.unique(np.round(tri.reshape(-1, 3), 4), axis=0, return_inverse=True)
    idx = idx.reshape(-1, 3)
    idx = idx[(idx[:, 0] != idx[:, 1]) & (idx[:, 1] != idx[:, 2]) & (idx[:, 0] != idx[:, 2])]
    lo, hi = v.min(axis=0), v.max(axis=0)
    v = v - [(lo[0] + hi[0]) / 2 - PLATE / 2, (lo[1] + hi[1]) / 2 - PLATE / 2, lo[2]]
    verts = "\n".join(f'     <vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}"/>' for x, y, z in v)
    tris = "\n".join(f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in idx)
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
 <metadata name="Title">{name}</metadata>
 <metadata name="Application">hardware/enclosure/stl_to_3mf.py</metadata>
 <resources>
  <object id="1" name="{name}" type="model">
   <mesh>
    <vertices>
{verts}
    </vertices>
    <triangles>
{tris}
    </triangles>
   </mesh>
  </object>
 </resources>
 <build>
  <item objectid="1"/>
 </build>
</model>
"""


def main(out_dir, paths):
    os.makedirs(out_dir, exist_ok=True)
    for p in paths:
        name = os.path.splitext(os.path.basename(p))[0]
        tri = triangles(p)
        size = np.ptp(tri.reshape(-1, 3), axis=0)
        assert size[0] <= PLATE and size[1] <= PLATE, f"{name} does not fit the plate"
        out = os.path.join(out_dir, name + ".3mf")
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("[Content_Types].xml", CONTENT_TYPES)
            z.writestr("_rels/.rels", RELS)
            z.writestr("3D/3dmodel.model", model_xml(name, tri))
        print(f"{out}: {size[0]:.1f} x {size[1]:.1f} x {size[2]:.1f} mm")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
