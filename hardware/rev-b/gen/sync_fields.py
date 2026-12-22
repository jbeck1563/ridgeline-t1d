"""Copy values and part fields (MPN, distributor PNs, height) from design.py + sourcing.py onto a board, so a
routed board picks up a value-only change without re-routing. Usage: python3 sync_fields.py BOARD.kicad_pcb"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcbnew  # noqa: E402
from design import PARTS  # noqa: E402
from sourcing import S  # noqa: E402


def apply(board):
    changed = 0
    # drill/place origin at the board's lower-left corner: Gerber, drill and CPL coordinates start at 0,0 there
    bb = board.GetBoardEdgesBoundingBox()
    org = pcbnew.VECTOR2I(bb.GetX(), bb.GetBottom())
    if board.GetDesignSettings().GetAuxOrigin() != org:
        board.GetDesignSettings().SetAuxOrigin(org)
        changed += 1
    for p in PARTS:
        fp = board.FindFootprintByReference(p['ref'])
        src = S.get(p['mpn'], {})
        fields = {'MPN': p['mpn'], 'Manufacturer': p['mfr'], 'Description': p['desc'], 'Mouser': src.get('mouser'),
                  'LCSC': src.get('lcsc'), 'Alternate': src.get('alt'),
                  'Height': src.get('height') and f"{src['height']:g}"}
        if fp.GetValue() != p['value']:
            fp.SetValue(p['value'])
            changed += 1
        for k, v in fields.items():
            if v and (not fp.HasField(k) or fp.GetFieldText(k) != v):
                fp.SetField(k, v)
                fp.GetFieldByName(k).SetVisible(False)
                changed += 1
    return changed


if __name__ == '__main__':
    b = pcbnew.LoadBoard(sys.argv[1])
    n = apply(b)
    pcbnew.SaveBoard(sys.argv[1], b)
    print('fields updated', n)
