"""Write the Rev B ordering BOM (CSV, and XLSX when openpyxl is installed) from design.py + sourcing.py, and check it
against the fab outputs that `pcb-preflight fab` wrote from the schematic and board.

Usage: python3 bom.py OUTDIR FABDIR
  OUTDIR gets endo-reader-revb-bom-order.csv/.xlsx. FABDIR holds endo-reader-revb-bom.csv and -cpl.csv; every
  fitted part must appear in both, with the same MPN, and nothing else may (exit 1 otherwise).
"""
import csv
import os
import re
import sys
from collections import OrderedDict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from design import PARTS  # noqa: E402
from sourcing import S  # noqa: E402

NAME = 'endo-reader-revb'
COLS = ['Item', 'Designator', 'Qty', 'Value', 'Footprint', 'Manufacturer', 'MPN', 'Mouser PN', 'DigiKey PN',
        'LCSC PN', 'LCSC Basic equivalent', 'JLC class', 'No substitution', 'Alternate (Mouser PN)', 'Notes']


def natkey(ref):
    m = re.match(r'([A-Z]+)(\d+)', ref)
    return (m.group(1), int(m.group(2))) if m else (ref, 0)


def rows():
    lines = OrderedDict()
    for p in sorted((p for p in PARTS if p['bom'] and not p['dnp']), key=lambda p: natkey(p['ref'])):
        lines.setdefault((p['mpn'], p['fp']), []).append(p)
    out = []
    for i, ((mpn, fp), ps) in enumerate(sorted(lines.items(), key=lambda kv: natkey(kv[1][0]['ref'])), 1):
        src, p = S[mpn], ps[0]
        nosub = p['nosub'] or p['lib'] not in ('Device:R', 'Device:C')  # plain R and C may take an equal part
        out.append([i, ','.join(q['ref'] for q in ps), len(ps), p['value'], fp.split(':')[-1], p['mfr'], mpn,
                    src['mouser'] or '-', 'search DigiKey by MPN', src['lcsc'] or '-', src['basic'] or '-', src['cls'],
                    'yes' if nosub else 'no (equal or better part allowed)', src['alt'] or '-', src['why']])
    return out


def check(fab):
    fitted = {p['ref']: p['mpn'] for p in PARTS if p['bom'] and not p['dnp']}
    bom = {}
    for r in csv.DictReader(open(os.path.join(fab, NAME + '-bom.csv'))):
        for ref in r['Designator'].split(','):
            bom[ref] = r['Mfg Part #']
    cpl = {r['Designator'] for r in csv.DictReader(open(os.path.join(fab, NAME + '-cpl.csv')))}
    errs = [f'{r}: design {fitted.get(r)} vs schematic BOM {bom.get(r)}' for r in sorted(set(fitted) | set(bom), key=natkey)
            if fitted.get(r) != bom.get(r)]
    errs += [f'{r}: in the BOM but not the CPL' for r in sorted(set(fitted) - cpl, key=natkey)]
    errs += [f'{r}: in the CPL but not the BOM' for r in sorted(cpl - set(fitted), key=natkey)]
    return errs


def main(out, fab):
    os.makedirs(out, exist_ok=True)
    data = rows()
    with open(os.path.join(out, NAME + '-bom-order.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(COLS)
        w.writerows(data)
    try:
        import openpyxl
        wb = openpyxl.Workbook()
        ws = wb.active
        ws.title = 'BOM'
        ws.append(COLS)
        for r in data:
            ws.append(r)
        ws.freeze_panes = 'A2'
        wb.save(os.path.join(out, NAME + '-bom-order.xlsx'))
    except ImportError:
        print('openpyxl not installed: CSV only')
    errs = check(fab)
    print(f'{sum(r[2] for r in data)} parts, {len(data)} lines; consistency with the schematic BOM and the CPL: '
          + ('OK' if not errs else f'{len(errs)} problem(s)'))
    for e in errs:
        print('  ' + e)
    return 1 if errs else 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:3]))
