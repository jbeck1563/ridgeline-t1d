"""Post-route clean-up: chamfer every track corner sharper than 90 degrees (HQDFM "Acute Angle Traces"),
then refill the zones. Run on the routed board; re-run DRC afterwards.

usage: fix_acute.py BOARD.kicad_pcb
"""
import math
import sys
from collections import defaultdict

import pcbnew


def key(v):
    return (v.x, v.y)


def chamfer(board, layer, p, a, ea, b, eb, extra):
    """Cut the acute corner between a and b at p: both pull back by d, a chamfer joins them, and a stub
    from p to the chamfer's middle keeps p (a pad, via or third track there) connected."""
    P = pcbnew.VECTOR2I(*p)
    A = a.GetEnd() if ea == 'S' else a.GetStart()
    B = b.GetEnd() if eb == 'S' else b.GetStart()
    ua = (A.x - P.x, A.y - P.y)
    ub = (B.x - P.x, B.y - P.y)
    la, lb = math.hypot(*ua), math.hypot(*ub)
    ang = math.degrees(math.acos(max(-1, min(1, (ua[0] * ub[0] + ua[1] * ub[1]) / (la * lb)))))
    if not 1.0 < ang < 89.5:
        return False
    d = min(pcbnew.FromMM(0.6), 0.45 * la, 0.45 * lb)
    A2 = pcbnew.VECTOR2I(int(P.x + ua[0] / la * d), int(P.y + ua[1] / la * d))
    B2 = pcbnew.VECTOR2I(int(P.x + ub[0] / lb * d), int(P.y + ub[1] / lb * d))
    (a.SetStart if ea == 'S' else a.SetEnd)(A2)
    (b.SetStart if eb == 'S' else b.SetEnd)(B2)
    w = min(a.GetWidth(), b.GetWidth())
    segs = [(A2, B2)]
    on_item = any(pad.GetPosition() == P for fp in board.GetFootprints() for pad in fp.Pads()) or \
        any(v.GetClass() == 'PCB_VIA' and v.GetPosition() == P for v in board.GetTracks())
    if extra or on_item:
        segs.append((P, pcbnew.VECTOR2I((A2.x + B2.x) // 2, (A2.y + B2.y) // 2)))
    for s0, s1 in segs:
        c = pcbnew.PCB_TRACK(board)
        c.SetStart(s0)
        c.SetEnd(s1)
        c.SetLayer(layer)
        c.SetNet(a.GetNet())
        c.SetWidth(w)
        board.Add(c)
    return True


def run(path):
    board = pcbnew.LoadBoard(path)
    fixed = 0
    for _ in range(4):  # a chamfer can leave a new corner beside another: repeat until none
        ends = defaultdict(list)
        for t in board.GetTracks():
            if t.GetClass() == 'PCB_TRACK' and t.GetStart() != t.GetEnd():
                ends[(t.GetLayer(), t.GetNetCode(), key(t.GetStart()))].append((t, 'S'))
                ends[(t.GetLayer(), t.GetNetCode(), key(t.GetEnd()))].append((t, 'E'))
        n = 0
        done = set()
        for (layer, _net, p), segs in ends.items():
            for i in range(len(segs)):
                for j in range(i + 1, len(segs)):
                    (a, ea), (b, eb) = segs[i], segs[j]
                    if id(a) in done or id(b) in done:
                        continue
                    if chamfer(board, layer, p, a, ea, b, eb, extra=len(segs) > 2):
                        done.update((id(a), id(b)))
                        n += 1
        fixed += n
        if not n:
            break
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    board.Save(path)
    print('acute corners chamfered:', fixed)


if __name__ == '__main__':
    run(sys.argv[1])
