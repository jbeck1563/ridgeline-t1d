"""Generate the Rev B KiCad 9 schematic (one sheet, a net label on every pin) from design.py.

Usage: python3 gen_sch.py OUTDIR
"""
import os
import sys
import uuid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import customlib  # noqa: E402
from design import GROUPS, PARTS, PWR_FLAGS  # noqa: E402
from symlib import lib_prop, pins_of, resolve  # noqa: E402
from sourcing import S  # noqa: E402

OUT = sys.argv[1]
NAME = 'endo-reader-revb'
ROOT_UUID = str(uuid.uuid5(uuid.NAMESPACE_URL, 'endo-reader-revb-root'))
W_SHEET, H_SHEET, MARGIN = 841, 594, 15  # A1 landscape


def U(key):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, 'endo-reader-revb/' + key))


def bbox(blk, pins):
    import re
    xs = [p['x'] for p in pins] or [0]
    ys = [p['y'] for p in pins] or [0]
    for m in re.finditer(r'\((?:start|end|xy|center) ([-\d.]+) ([-\d.]+)\)', blk):
        xs.append(float(m.group(1)))
        ys.append(float(m.group(2)))
    return min(xs), max(xs), min(ys), max(ys)


def snap(v, g=2.54):
    return round(v / g) * g


def fmt(v):
    return f'{v:.3f}'.rstrip('0').rstrip('.')


SYMS = {}
for p in PARTS:
    SYMS.setdefault(p['lib'], resolve(p['lib'], customlib.symbol))
SYMS['power:PWR_FLAG'] = resolve('power:PWR_FLAG')

items, label_pts = [], {}


def label(net, x, y, ang):
    key = (round(x, 3), round(y, 3))
    if key in label_pts:
        assert label_pts[key] == net, (key, net, label_pts[key])
        return
    label_pts[key] = net
    # global labels: the net is then named NET, not /NET, matching the board (DRC schematic parity)
    just = {0: 'left', 180: 'right', 90: 'left', 270: 'right'}[ang]
    items.append(f'(global_label "{net}" (shape passive) (at {fmt(x)} {fmt(y)} {ang}) (fields_autoplaced yes) '
                 f'(effects (font (size 1.27 1.27)) (justify {just})) (uuid "{U("lbl" + net + str(key))}"))')


def prop(k, v, x, y, hide):
    h = ' (hide yes)' if hide else ''
    return f'(property "{k}" "{v}" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)){h}))'


def place(p, X, Y, pins):
    blk = SYMS[p['lib']]
    ref = p['ref']
    nums = list(dict.fromkeys(q['num'] for q in pins))
    x0, x1, y0, y1 = bbox(blk, pins)
    fields = [prop('Reference', ref, X, Y - y1 - 2.54, False), prop('Value', p['value'], X, Y - y0 + 2.54, False),
              prop('Footprint', p['fp'], X, Y, True), prop('Datasheet', lib_prop(blk, 'Datasheet'), X, Y, True),
              prop('Description', p['desc'] or lib_prop(blk, 'Description'), X, Y, True)]
    src = S.get(p['mpn'], {})
    for k, v in (('MPN', p['mpn']), ('Manufacturer', p['mfr']), ('Mouser', src.get('mouser')), ('LCSC', src.get('lcsc')),
                 ('Alternate', src.get('alt')), ('Height', src.get('height') and f"{src['height']:g}")):
        if v:
            fields.append(prop(k, v, X, Y, True))
    pin_txt = ' '.join(f'(pin "{n}" (uuid "{U(ref + "/pin/" + n)}"))' for n in nums)
    items.append(f'(symbol (lib_id "{p["lib"]}") (at {fmt(X)} {fmt(Y)} 0) (unit 1) (exclude_from_sim no) '
                 f'(in_bom {"yes" if p["bom"] else "no"}) (on_board yes) (dnp {"yes" if p["dnp"] else "no"}) '
                 f'(uuid "{U(ref)}") {" ".join(fields)} {pin_txt} '
                 f'(instances (project "{NAME}" (path "/{ROOT_UUID}" (reference "{ref}") (unit 1)))))')
    seen = set()
    for pin in pins:
        px, py = X + pin['x'], Y - pin['y']
        num = pin['num']
        if num in p['pins']:
            label(p['pins'][num], px, py, {0: 180, 180: 0, 90: 270, 270: 90}[pin['ang']])
        elif num in p['nc']:
            if (px, py) not in seen:
                items.append(f'(no_connect (at {fmt(px)} {fmt(py)}) (uuid "{U(ref + "/nc/" + num)}"))')
        else:
            raise SystemExit(f'{ref} pin {num} ({pin["name"]}) unassigned')
        seen.add((px, py))
    for num in p['pins']:
        assert num in nums, f'{ref}: pin {num} not in symbol {p["lib"]}'


cx, cy, rowh = MARGIN, 25, 0
for g, title in GROUPS:
    parts = [p for p in PARTS if p['group'] == g]
    if cx > MARGIN:
        cx, cy, rowh = MARGIN, cy + rowh + 8, 0
    items.append(f'(text "{title}" (exclude_from_sim no) (at {fmt(cx)} {fmt(cy)} 0) '
                 f'(effects (font (size 2.54 2.54) (bold yes)) (justify left bottom)) (uuid "{U("title" + g)}"))')
    cy += 6
    for p in parts:
        blk = SYMS[p['lib']]
        pins = pins_of(blk)
        x0, x1, y0, y1 = bbox(blk, pins)
        width = {a: max([len(p['pins'].get(q['num'], '')) for q in pins if q['ang'] == a] + [0]) * 1.1 + 4
                 for a in (0, 90, 180, 270)}
        w = (x1 - x0) + width[0] + width[180] + 6
        h = (y1 - y0) + width[270] + width[90] + 4
        if cx + w > W_SHEET - MARGIN:
            cx, cy, rowh = MARGIN, cy + rowh + 4, 0
        place(p, snap(cx + width[0] - x0), snap(cy + width[270] + y1), pins)
        cx += w
        rowh = max(rowh, h)
    cx, cy, rowh = MARGIN, cy + rowh + 4, 0

cy += 6
for i, net in enumerate(PWR_FLAGS):
    X, Y = snap(MARGIN + 10 + i * 30), snap(cy + 10)
    ref = f'#FLG0{i + 1}'
    items.append(f'(symbol (lib_id "power:PWR_FLAG") (at {fmt(X)} {fmt(Y)} 0) (unit 1) (exclude_from_sim no) '
                 f'(in_bom yes) (on_board yes) (dnp no) (uuid "{U(ref)}") {prop("Reference", ref, X, Y - 3.81, True)} '
                 f'{prop("Value", "PWR_FLAG", X, Y - 3.81, False)} {prop("Footprint", "", X, Y, True)} '
                 f'{prop("Datasheet", "", X, Y, True)} {prop("Description", "", X, Y, True)} '
                 f'(pin "1" (uuid "{U(ref + "/1")}")) '
                 f'(instances (project "{NAME}" (path "/{ROOT_UUID}" (reference "{ref}") (unit 1)))))')
    label(net, X, Y, 270)
assert cy + 20 < H_SHEET, f'sheet overflow: {cy}'

sch = f'''(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid "{ROOT_UUID}") (paper "A1")
(title_block (title "Dirt bike reader Rev B") (date "2026-12-21") (rev "B")
 (company "omni-endo-ai-mcp") (comment 1 "ESP32-S3-MINI-1-N8, BQ25185, MAX17048, TPS63031, 1.5 F hold-up, TPL5010, GDEY029T94 2.9 in e-paper")
 (comment 2 "Generated by hardware/rev-b/gen/gen_sch.py from design.py: edit design.py, not this file"))
(lib_symbols
{chr(10).join(SYMS.values())}
)
{chr(10).join(items)}
(sheet_instances (path "/" (page "1")))
(embedded_fonts no)
)
'''
open(os.path.join(OUT, NAME + '.kicad_sch'), 'w').write(sch)
os.makedirs(os.path.join(OUT, 'endo.pretty'), exist_ok=True)
open(os.path.join(OUT, 'endo.kicad_sym'), 'w').write(
    '(kicad_symbol_lib (version 20241209) (generator "endo-reader-gen") (generator_version "9.0")\n'
    + customlib.symbol('BQ25185') + '\n' + customlib.symbol('MAX17048') + '\n)\n')
open(os.path.join(OUT, 'endo.pretty', 'Eaton_PHV-5R4V155_Horizontal.kicad_mod'), 'w').write(customlib.supercap_footprint() + '\n')
open(os.path.join(OUT, 'endo.pretty', customlib.FPC_DUAL + '.kicad_mod'), 'w').write(customlib.fpc_dual_footprint())
symlibs = sorted(({p['lib'].split(':')[0] for p in PARTS} | {'power'}) - {'endo'})
fplibs = sorted(({p['fp'].split(':')[0] for p in PARTS} | {'Fiducial'}) - {'endo'})
open(os.path.join(OUT, 'sym-lib-table'), 'w').write(
    '(sym_lib_table (version 7)\n  (lib (name "endo")(type "KiCad")(uri "${KIPRJMOD}/endo.kicad_sym")(options "")(descr "Project parts"))\n'
    + ''.join(f'  (lib (name "{n}")(type "KiCad")(uri "${{KICAD9_SYMBOL_DIR}}/{n}.kicad_sym")(options "")(descr ""))\n' for n in symlibs)
    + ')\n')
open(os.path.join(OUT, 'fp-lib-table'), 'w').write(
    '(fp_lib_table (version 7)\n  (lib (name "endo")(type "KiCad")(uri "${KIPRJMOD}/endo.pretty")(options "")(descr "Project footprints"))\n'
    + ''.join(f'  (lib (name "{n}")(type "KiCad")(uri "${{KICAD9_FOOTPRINT_DIR}}/{n}.pretty")(options "")(descr ""))\n' for n in fplibs)
    + ')\n')
print('symbols', len(PARTS), 'labels', len(label_pts), 'height used', round(cy))
