"""Copy values and part fields (MPN, distributor PNs, height) from design.py + sourcing.py onto a board, so a
routed board picks up a value-only change without re-routing. A changed footprint is swapped in place (same position,
rotation, fields and pad nets): only for a land whose numbered pads keep their places, as the tracks stay where they
are; DRC shows any that do not. Usage: python3 sync_fields.py BOARD.kicad_pcb"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcbnew  # noqa: E402
from design import PARTS  # noqa: E402
from sourcing import S  # noqa: E402


def swap(board, old, fpid):
    """Replace footprint `old` with library footprint `fpid`, keeping placement, fields and pad nets."""
    lib, name = fpid.split(':')
    path = (os.path.join(os.path.dirname(board.GetFileName()), 'endo.pretty') if lib == 'endo'
            else f'/usr/share/kicad/footprints/{lib}.pretty')
    new = pcbnew.FootprintLoad(path, name)
    assert new, fpid
    new.SetFPID(pcbnew.LIB_ID(lib, name))
    board.Add(new)
    new.SetPosition(old.GetPosition())
    new.SetOrientation(old.GetOrientation())
    for f in old.GetFields():
        n = new.GetFieldByName(f.GetName()) if new.HasField(f.GetName()) else None
        if n is None:
            new.SetField(f.GetName(), f.GetText())
            n = new.GetFieldByName(f.GetName())
        n.SetText(f.GetText())
        n.SetVisible(f.IsVisible())
        n.SetLayer(f.GetLayer())
        n.SetPosition(f.GetPosition())
        n.SetTextAngle(f.GetTextAngle())
    new.SetPath(old.GetPath())
    new.SetSheetname(old.GetSheetname())
    new.SetSheetfile(old.GetSheetfile())
    new.SetAttributes(old.GetAttributes())
    nets = {p.GetNumber(): p.GetNet() for p in old.Pads()}
    for p in new.Pads():
        if p.GetNumber() in nets:
            p.SetNet(nets[p.GetNumber()])
    board.Remove(old)
    return new


def apply(board):
    changed = swapped = 0
    # drill/place origin at the board's lower-left corner: Gerber, drill and CPL coordinates start at 0,0 there
    bb = board.GetBoardEdgesBoundingBox()
    org = pcbnew.VECTOR2I(bb.GetX(), bb.GetBottom())
    if board.GetDesignSettings().GetAuxOrigin() != org:
        board.GetDesignSettings().SetAuxOrigin(org)
        changed += 1
    for p in PARTS:
        fp = board.FindFootprintByReference(p['ref'])
        if fp.GetFPIDAsString() != p['fp']:
            fp = swap(board, fp, p['fp'])
            changed += 1
            swapped += 1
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
    if swapped:
        pcbnew.ZONE_FILLER(board).Fill(board.Zones())  # the swapped pads need the pours refilled round them
    return changed


if __name__ == '__main__':
    b = pcbnew.LoadBoard(sys.argv[1])
    n = apply(b)
    pcbnew.SaveBoard(sys.argv[1], b)
    print('fields updated', n)
