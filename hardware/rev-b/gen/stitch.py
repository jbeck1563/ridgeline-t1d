"""Post-route: tie GND pour pieces that the routing cut off from the rest of the ground with a stitching via.

The F.Cu and B.Cu GND pours are joined by vias and pads. A piece of pour whose only links are to other cut-off
pieces shows up in DRC as an unconnected zone. This finds such groups (union of pour pieces through vias, GND
tracks and pads) and drops one via where a piece of the group overlaps the main pour of the other layer, at least
a via radius inside both fills (the fills already keep clearance to other nets) and clear of pads and holes.
The grouping is by points (pad centres, via positions), so it can report a group that KiCad sees as
connected: KiCad's DRC (unconnected items) is the judge. Usage: python3 stitch.py BOARD.kicad_pcb   (refills the zones and saves)
"""
import sys

import pcbnew

VIA_D, VIA_DRILL = 0.6, 0.3
PAD_GAP = 0.25  # via copper to any pad (preflight wants no via within 0.15 mm of an SMD pad)
HOLE_GAP = 0.3  # via hole to any other hole, edge to edge


def frags(board):
    out = {}
    for z in board.Zones():
        if not z.GetIsRuleArea() and z.GetNetname() == 'GND':
            out[z.GetLayer()] = z.GetFilledPolysList(z.GetLayer())
    return out


def inside(ps, i, p):
    return ps.Outline(i).PointInside(p) and not any(ps.Hole(i, j).PointInside(p) for j in range(ps.HoleCount(i)))


def where(fr, L, p):
    ps = fr[L]
    for i in range(ps.OutlineCount()):
        if inside(ps, i, p):
            return (L, i)
    return None


def groups(board, fr):
    par = {}

    def find(x):
        par.setdefault(x, x)
        while par[x] != x:
            x = par[x]
        return x

    def join(a, b):
        if a and b:
            par[find(a)] = find(b)

    F, B = pcbnew.F_Cu, pcbnew.B_Cu
    for L in (F, B):
        for i in range(fr[L].OutlineCount()):
            find((L, i))
    for t in board.GetTracks():
        if t.GetNetname() != 'GND':
            continue
        if t.GetClass() == 'PCB_VIA':
            join(where(fr, F, t.GetPosition()), where(fr, B, t.GetPosition()))
        else:
            join(where(fr, t.GetLayer(), t.GetStart()), where(fr, t.GetLayer(), t.GetEnd()))
    for p in board.GetPads():
        if p.GetNetname() == 'GND':
            on = [where(fr, L, p.GetPosition()) for L in (F, B) if p.IsOnLayer(L)]
            for a in on[1:]:
                join(on[0], a)
    g = {}
    for k in list(par):
        g.setdefault(find(k), []).append(k)
    return list(g.values())


def deflated(ps, i, r):
    one = pcbnew.SHAPE_POLY_SET()
    one.AddOutline(ps.Outline(i))
    for j in range(ps.HoleCount(i)):
        one.AddHole(ps.Hole(i, j))
    one.Deflate(pcbnew.FromMM(r), pcbnew.CORNER_STRATEGY_ROUND_ALL_CORNERS, pcbnew.FromMM(0.005))
    return one


def clear(board, p):
    r = VIA_D / 2
    for pad in board.GetPads():
        if pad.HitTest(p, pcbnew.FromMM(r + PAD_GAP)):
            return False
    for t in board.GetTracks():
        if t.GetClass() == 'PCB_VIA':
            d = (t.GetPosition() - p).EuclideanNorm()
            if d < pcbnew.FromMM(VIA_DRILL / 2 + HOLE_GAP) + t.GetDrillValue() / 2:
                return False
    return True


def run(board):
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    fr = frags(board)
    main = max(groups(board, fr), key=len)
    added = 0
    for g in groups(board, fr):
        if g is main or set(g) & set(main):
            continue
        done = False
        for (L, i) in g:
            other = pcbnew.B_Cu if L == pcbnew.F_Cu else pcbnew.F_Cu
            mine = deflated(fr[L], i, VIA_D / 2 + 0.05)
            targets = [deflated(fr[other], j, VIA_D / 2 + 0.05) for (M, j) in main if M == other]
            bb = fr[L].Outline(i).BBox()
            step = pcbnew.FromMM(0.1)
            for x in range(bb.GetX(), bb.GetRight(), step):
                for y in range(bb.GetY(), bb.GetBottom(), step):
                    p = pcbnew.VECTOR2I(x, y)
                    if mine.Contains(p) and any(t.Contains(p) for t in targets) and clear(board, p):
                        v = pcbnew.PCB_VIA(board)
                        v.SetPosition(p)
                        v.SetWidth(pcbnew.FromMM(VIA_D))
                        v.SetDrill(pcbnew.FromMM(VIA_DRILL))
                        v.SetNet(board.FindNet('GND'))
                        board.Add(v)
                        added += 1
                        done = True
                        break
                if done:
                    break
            if done:
                break
        if not done:
            print('stitch: no room for a via in', g)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    return added


if __name__ == '__main__':
    b = pcbnew.LoadBoard(sys.argv[1])
    n = run(b)
    pcbnew.SaveBoard(sys.argv[1], b)
    print('stitching vias added', n)
