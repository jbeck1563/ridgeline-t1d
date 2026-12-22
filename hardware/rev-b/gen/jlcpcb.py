"""Write the JLCPCB order files for Rev B: BOM and CPL in JLCPCB's upload formats, the Gerber zip beside them, and a
check of the board against JLCPCB's published PCB and assembly limits.

Usage: python3 jlcpcb.py FABDIR OUTDIR
  FABDIR: the `pcb-preflight fab` outputs (endo-reader-revb-gerbers.zip and -cpl.csv). OUTDIR gets
  endo-reader-revb-jlcpcb-gerbers.zip, -bom.csv and -cpl.csv. Exit 1 if a check fails.

Parts: every fitted part with an LCSC PN JLCPCB can place. A no-substitution part goes as its exact LCSC PN, or as the
stocked alternate in sourcing.JLC. A plain resistor or capacitor goes as its JLC Basic equivalent when sourcing gives
one (no Extended loading fee). C1 (leaded supercap, not at LCSC) is left out: it is hand-fitted (ORDERING.md).

Rotation: JLCPCB places each LCSC part on its own EasyEDA footprint, whose zero orientation is not always KiCad's.
LCSC_ROT adds the correction per LCSC part, checked in JLCPCB's placement preview; ROT, per KiCad footprint, covers
only parts not in LCSC_ROT. JLCPCB's CPL rotation is counter-clockwise positive, viewed from the top
(jlcpcb.com/help/article/pick-place-file-for-pcb-assembly). VERIFIED_CPL pins the CPL values the preview check passed.
"""
import csv
import json
import math
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcbnew  # noqa: E402
from bom import natkey  # noqa: E402
from design import PARTS  # noqa: E402
from sourcing import JLC, S  # noqa: E402

NAME = 'endo-reader-revb'
BOARD = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'kicad', NAME + '.kicad_pcb')
HAND_FIT = {'C1'}  # leaded, not at LCSC: fitted by hand after delivery (or consigned), ORDERING.md

# (KiCad footprint name pattern, degrees added to KiCad's rotation, source).
# db = JLCKicadTools cpl_rotations_db.csv (github.com/matthewlai/JLCKicadTools), the community table of KiCad -> JLCPCB
# offsets. "family" = not in the db; taken from the db rows of the same package family.
ROT = [
    (r'^SOT-23(-6)?$', -90, 'db "^SOT-23" (SOT-23 and SOT-23-6)'),
    (r'^SOT-363_', 180, 'db "^SOT-363"'),
    (r'^SOT-323_', -90, 'family: 3-pin SOT-323 laid out as SOT-23'),
    (r'WSON-10|TDFN-8', 270, 'family: db gives 270 for DFN-, VSON-8, USON-10, UDFN-10'),
]

# LCSC PN -> (degrees added to KiCad's rotation, parts). From the captain's check of the JLCPCB placement preview,
# 2026-12-22: each part's pin 1 dot on the silk pin 1 mark. The two footprints sharing SOT-23-6 differ (C7519 -90,
# C473912 and C2681320 180), so the correction follows the LCSC part, not the KiCad package.
LCSC_ROT = {
    'C144153': (180, 'Q1'),
    'C282405': (180, 'Q2, Q3'),
    'C469327': (180, 'Q4'),
    'C19725033': (270, 'U2'),
    'C2682616': (270, 'U3'),
    'C15516': (90, 'U4: less certain, check it on the next upload'),
    'C2869734': (270, 'U5'),
    'C473912': (180, 'U6'),
    'C2681320': (180, 'U7'),
    'C7519': (270, 'U8'),
}

# CPL rotations that passed the 2026-12-22 preview check. A change here needs a new preview check.
VERIFIED_CPL = {'Q1': 180, 'Q2': 180, 'Q3': 180, 'Q4': 180, 'U2': 270, 'U3': 270, 'U4': 90, 'U5': 270, 'U6': 180,
                'U7': 180, 'U8': 0}


def rotation(fp_name, lcsc=None):
    if lcsc in LCSC_ROT:
        return LCSC_ROT[lcsc][0]
    for pat, deg, _ in ROT:
        if re.search(pat, fp_name):
            return deg
    return 0


def placed():
    """{ref: (comment, footprint, LCSC PN)} for every part JLCPCB places."""
    out = {}
    for p in PARTS:
        if not p['bom'] or p['dnp'] or p['ref'] in HAND_FIT:
            continue
        src = S[p['mpn']]
        plain = not p['nosub'] and p['lib'] in ('Device:R', 'Device:C')
        lcsc = (src['basic'] if plain and src['basic'] else JLC[p['mpn']][0] if p['mpn'] in JLC else src['lcsc'])
        assert lcsc, f"{p['ref']} {p['mpn']}: no LCSC part"
        comment = p['value'] if p['lib'] in ('Device:R', 'Device:C') else JLC.get(p['mpn'], (0, p['mpn']))[1]
        out[p['ref']] = (comment, p['fp'].split(':')[-1], lcsc)
    return out


def write_bom(parts, path):
    lines = {}
    for ref in sorted(parts, key=natkey):
        lines.setdefault(parts[ref], []).append(ref)
    with open(path, 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['Comment', 'Designator', 'Footprint', 'JLCPCB Part #'])
        for (comment, fp, lcsc), refs in sorted(lines.items(), key=lambda kv: natkey(kv[1][0])):
            w.writerow([comment, ','.join(refs), fp, lcsc])
    return len(lines)


def j3_offset(board):
    """J3 goes on as the XUNPU part: its centre is the middle of the XUNPU land (pins x +-5.75, nails out to
    x +-8.44; y from the pin tops at -2.475 to the nail ends at 1.975 in the footprint frame), not the FH12 body.
    Returns the board-frame (x, y-up) centre in mm from the drill/place origin."""
    fp = board.FindFootprintByReference('J3')
    a = math.radians(fp.GetOrientationDegrees())  # counter-clockwise on screen, y down
    lx, ly = 0.0, -0.25
    x = pcbnew.ToMM(fp.GetX()) + lx * math.cos(a) + ly * math.sin(a)
    y = pcbnew.ToMM(fp.GetY()) - lx * math.sin(a) + ly * math.cos(a)
    o = board.GetDesignSettings().GetAuxOrigin()
    return x - pcbnew.ToMM(o.x), pcbnew.ToMM(o.y) - y


def write_cpl(parts, fab_cpl, board, path):
    rows = {r['Designator']: r for r in csv.DictReader(open(fab_cpl))}
    missing = sorted(set(parts) - set(rows), key=natkey)
    assert not missing, f'not in the fab CPL: {missing}'
    j3 = j3_offset(board)
    with open(path, 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
        for ref in sorted(parts, key=natkey):
            r = rows[ref]
            assert r['Layer'] == 'Top', ref
            x, y = (j3 if ref == 'J3' else (float(r['Mid X(mm)']), float(r['Mid Y(mm)'])))
            rot = (float(r['Rotation']) + rotation(*parts[ref][1:])) % 360
            assert VERIFIED_CPL.get(ref, rot) == rot, f'{ref}: {rot:g}, preview-checked {VERIFIED_CPL[ref]}'
            w.writerow([ref, f'{x:.4f}mm', f'{y:.4f}mm', 'Top', f'{rot:g}'])


def capability(board):
    """JLCPCB 2-layer 1 oz limits (jlcpcb.com/capabilities/pcb-capabilities, read 2026-12-22) against the board.
    Returns [(item, board value, JLCPCB limit, ok)]."""
    mm = pcbnew.ToMM
    tracks = [t for t in board.GetTracks() if t.GetClass() == 'PCB_TRACK']
    vias = [t for t in board.GetTracks() if t.GetClass() == 'PCB_VIA']
    pth = [p for p in board.GetPads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]
    npth = [p for p in board.GetPads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH]
    bb = board.GetBoardEdgesBoundingBox()
    ds = board.GetDesignSettings()
    w = min(mm(t.GetWidth()) for t in tracks)
    vd = min(mm(v.GetDrillValue()) for v in vias)
    vD = min(mm(v.GetWidth(pcbnew.F_Cu)) for v in vias)
    ring_v = min((mm(v.GetWidth(pcbnew.F_Cu)) - mm(v.GetDrillValue())) / 2 for v in vias)
    ring_p = min((min(mm(p.GetSize().x), mm(p.GetSize().y)) - mm(p.GetDrillSize().x)) / 2 for p in pth)
    holes = [mm(p.GetDrillSize().x) for p in pth + npth] + [vd]
    size = (mm(bb.GetWidth()), mm(bb.GetHeight()))
    pro = json.load(open(BOARD.replace('.kicad_pcb', '.kicad_pro')))
    clr = min(c['clearance'] for c in pro['net_settings']['classes'])
    return [
        ('Min track width', w, 0.10, w >= 0.10),
        ('Min clearance (net classes)', clr, 0.10, clr >= 0.10),
        ('Min via drill / diameter', f'{vd:g} / {vD:g}', '0.15 / 0.25', vd >= 0.15 and vD >= 0.25),
        ('Min via annular ring', round(ring_v, 3), 0.13, ring_v >= 0.13),
        ('Min PTH pad annular ring', round(ring_p, 3), 0.18, ring_p >= 0.18),
        ('Min drill (pads and vias)', min(holes), 0.15, min(holes) >= 0.15),
        ('Copper to board edge (board rule)', mm(ds.m_CopperEdgeClearance), 0.2, mm(ds.m_CopperEdgeClearance) >= 0.2),
        ('Board size (mm)', f'{size[0]:g} x {size[1]:g}', 'PCB 3 x 3 min; Economic PCBA 10 x 10 min',
         min(size) >= 10),
        ('Assembly side', 'top only', 'Economic PCBA: single side', all(
            fp.GetLayer() == pcbnew.F_Cu for fp in board.Footprints())),
    ]


def main(fab, out):
    os.makedirs(out, exist_ok=True)
    board = pcbnew.LoadBoard(BOARD)
    parts = placed()
    assert set(JLC) <= set(S), set(JLC) - set(S)  # every alternate replaces a part of the design
    n = write_bom(parts, os.path.join(out, NAME + '-jlcpcb-bom.csv'))
    write_cpl(parts, os.path.join(fab, NAME + '-cpl.csv'), board, os.path.join(out, NAME + '-jlcpcb-cpl.csv'))
    shutil.copyfile(os.path.join(fab, NAME + '-gerbers.zip'), os.path.join(out, NAME + '-jlcpcb-gerbers.zip'))
    print(f'JLCPCB: {len(parts)} parts, {n} BOM lines (hand-fit: {", ".join(sorted(HAND_FIT))}) in {out}')
    rot = sorted({(parts[r][1:], rotation(*parts[r][1:])) for r in parts if rotation(*parts[r][1:])})
    for (fp, lcsc), deg in rot:
        print(f'  rotation {deg:+d}: {lcsc} {fp}')
    bad = 0
    for item, val, lim, ok in capability(board):
        print(f'  {"ok  " if ok else "FAIL"} {item}: {val} (JLCPCB {lim})')
        bad += not ok
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:3]))
