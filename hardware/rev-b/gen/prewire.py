"""Fixed copper added before Freerouting: a GND via beside every F.Cu GND pad (B.Cu is the GND plane),
vias under the module's exposed pad, and straight 0.2 mm escape stubs on U2's 0.4 mm pitch pads
(Freerouting will not neck below 0.25 mm). All of it is locked, so the router keeps it.
"""
import math

import pcbnew

VIA_D, VIA_DRILL = 0.6, 0.3
CLR = 0.2          # copper clearance to other nets
PAD_HOLE = 0.15    # preflight: via drill at least 0.15 mm from any SMD pad (no via in pad)
EDGE = 0.5


def run(board, OX, OY, W, H):
    gnd = board.FindNet('GND')
    F = pcbnew.F_Cu

    def P(x, y):
        return pcbnew.VECTOR2I(pcbnew.FromMM(OX + x), pcbnew.FromMM(OY + y))

    def xy(v):
        return pcbnew.ToMM(v.x) - OX, pcbnew.ToMM(v.y) - OY

    pads, courts = [], []
    for fp in board.GetFootprints():
        fp.BuildCourtyardCaches()
        c = fp.GetCourtyard(pcbnew.F_CrtYd)
        if c.OutlineCount():
            courts.append((fp.GetReference(), c))
        for pad in fp.Pads():
            if pad.IsOnLayer(F) or pad.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
                pads.append(pad)
    keepouts = [z for z in board.Zones() if z.GetIsRuleArea()]
    vias, tracks = [], []

    def dist_poly(poly, x, y):
        # distance from point to polygon set (0 inside)
        pt = P(x, y)
        if poly.Contains(pt):
            return 0.0
        return pcbnew.ToMM(int(math.sqrt(poly.SquaredDistance(pt))))

    def pad_dist(pad, x, y):
        return dist_poly(pad.GetEffectivePolygon(F, pcbnew.ERROR_INSIDE), x, y)

    def seg_clear(pad, a, b, w):
        # sample the segment: conservative and plenty fast for a few hundred stubs
        n = max(2, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 0.05))
        return min(pad_dist(pad, a[0] + (b[0] - a[0]) * t / n, a[1] + (b[1] - a[1]) * t / n) for t in range(n + 1)) - w / 2

    def via_ok(x, y, net, own=None):
        r = VIA_D / 2
        if x < EDGE + r or y < EDGE + r or x > W - EDGE - r or y > H - EDGE - r:
            return False
        for z in keepouts:
            if z.GetDoNotAllowVias() and z.Outline().Contains(P(x, y)):
                return False
        for vx, vy in vias:
            if math.hypot(vx - x, vy - y) < VIA_D + 0.2:
                return False
        for t in tracks:
            if t[3] != net and _seg_pt(t[0], t[1], (x, y)) < t[2] / 2 + r + CLR:
                return False
        for pad in pads:
            if pad.GetDrillSize().x:  # hole to via copper (NPTH pegs have no copper polygon)
                hx, hy = xy(pad.GetPosition())
                if math.hypot(hx - x, hy - y) < pcbnew.ToMM(pad.GetDrillSize().x) / 2 + r + 0.3:
                    return False
            d = pad_dist(pad, x, y)
            same = pad.GetNetCode() == net.GetNetCode()
            if same and pad.GetAttribute() == pcbnew.PAD_ATTRIB_SMD and d < VIA_DRILL / 2 + PAD_HOLE:
                return False
            if not same and d < r + CLR:
                return False
        for ref, c in courts:
            if ref != own and dist_poly(c, x, y) < r and not ref.startswith('U1'):
                return False
        return True

    def track_ok(a, b, w, net, skip_pad):
        for pad in pads:
            if pad is skip_pad or pad.GetNetCode() == net.GetNetCode():
                continue
            if seg_clear(pad, a, b, w) < CLR:
                return False
        for t in tracks:
            if t[3] != net and _seg_seg(a, b, t[0], t[1]) < (w + t[2]) / 2 + CLR:
                return False
        return True

    def add_track(a, b, w, net):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(P(*a))
        t.SetEnd(P(*b))
        t.SetWidth(pcbnew.FromMM(w))
        t.SetLayer(F)
        t.SetNet(net)
        t.SetLocked(True)
        board.Add(t)
        tracks.append((a, b, w, net))

    def add_via(x, y, net):
        v = pcbnew.PCB_VIA(board)
        v.SetPosition(P(x, y))
        v.SetWidth(pcbnew.FromMM(VIA_D))
        v.SetDrill(pcbnew.FromMM(VIA_DRILL))
        v.SetNet(net)
        v.SetLocked(True)
        board.Add(v)
        vias.append((x, y))

    # 1. U2 (BQ25185, 0.4 mm pitch): 0.2 mm stubs that fan the pads out to 0.8 mm pitch, ending 1.0 mm past the
    #    pad end: straight, then 45 degrees to the common end column.
    u2 = board.FindFootprintByReference('U2')
    fx, fy = xy(u2.GetPosition())
    for pad in u2.Pads():
        if pad.GetNumber() in ('', '11'):
            continue
        cx, cy = xy(pad.GetPosition())
        sx = 1 if cx > fx else -1
        off = cy - fy
        k = round(abs(off) / 0.4)           # 0, 1 or 2 pitches from the centre pad
        x0 = fx + sx * (1.475 + 0.2)        # 0.2 mm past the pad end
        xb = x0 + sx * (2 - k) * 0.4        # outer pads bend first, so the 45 degree runs stay 0.57 mm apart
        xe = x0 + sx * 0.8
        add_track((cx, cy), (xb, cy), 0.2, pad.GetNet())
        if k:
            add_track((xb, cy), (xe, fy + 2 * off), 0.2, pad.GetNet())
        if pad.GetNetCode() == gnd.GetNetCode():
            add_track((xe, fy + 2 * off), (xe + sx * 0.4, fy + 2 * off), 0.3, gnd)
            add_via(xe + sx * 0.4, fy + 2 * off, gnd)

    # U2 exposed pad: a 0.3 mm track straight down out of the package (no pins on that side) to a GND via.
    ep = [p for p in u2.Pads() if p.GetNumber() == '11'][0]
    ex, ey = xy(ep.GetPosition())
    add_track((ex, ey), (ex, fy + 2.2), 0.5, gnd)   # 0.5 mm: the charger's heat path (up to ~1 W at 600 mA)
    add_via(ex - 0.45, fy + 2.2, gnd)
    add_via(ex + 0.45, fy + 2.2, gnd)
    add_track((ex - 0.45, fy + 2.2), (ex + 0.45, fy + 2.2), 0.5, gnd)

    # 1b. U4 (TPS63031, WSON-10): PGND (3), PS/SYNC (7) and GND (9) sit between switch and input pins, so tie them
    #     inward to the exposed pad, and take the exposed pad out between pins 5 and 6 to a GND via.
    u4 = board.FindFootprintByReference('U4')
    gx, gy = xy(u4.GetPosition())
    for pad in u4.Pads():
        if pad.GetNumber() in ('3', '7', '9'):
            cx, cy = xy(pad.GetPosition())
            add_track((cx, cy), (gx + (0.5 if cx > gx else -0.5), cy), 0.25, gnd)
    add_track((gx, gy), (gx, gy + 2.3), 0.4, gnd)
    add_via(gx, gy + 2.3, gnd)

    # 2. Module exposed pad: three vias between the EP grid and the GND pad row (under the module, tented).
    u1 = board.FindFootprintByReference('U1')
    ux, uy = xy(u1.GetPosition())
    rot = u1.GetOrientationDegrees()
    for lx in (-1.65, 0.0, 1.65):
        ly = -1.6
        a = math.radians(-rot)
        x = ux + lx * math.cos(a) - ly * math.sin(a)
        y = uy + lx * math.sin(a) + ly * math.cos(a)
        add_via(x, y, gnd)

    # 2b. SW1's GND pad sits between its two BUTTON pads, and the router closes BUTTON round it: take it straight
    #     inward (away from the edge) to a via where both pours are wide (round 4 left it on an island).
    sw = board.FindFootprintByReference('SW1')
    sp = [q for q in sw.Pads() if q.GetNumber() == '2'][0]
    sx_, sy_ = xy(sp.GetPosition())
    add_track((sx_, sy_), (sx_, sy_ + 3.4), 0.3, gnd)
    add_via(sx_, sy_ + 3.4, gnd)

    # 3. A via beside every other F.Cu SMD GND pad.
    done = 0
    seen = set()
    for pad in pads:
        if pad.GetNetCode() != gnd.GetNetCode() or pad.GetAttribute() != pcbnew.PAD_ATTRIB_SMD:
            continue
        ref = pad.GetParentFootprint().GetReference()
        if ref in ('U1', 'U2', 'U4', 'SW1'):
            continue
        cx, cy = xy(pad.GetPosition())
        if (round(cx, 2), round(cy, 2)) in seen:  # stacked pads (USB-C A1/B12) share one via
            continue
        seen.add((round(cx, 2), round(cy, 2)))
        sz = pad.GetSize()
        half = max(pcbnew.ToMM(sz.x), pcbnew.ToMM(sz.y)) / 2
        placed = False
        for rr in (half + 0.55, half + 0.8, half + 1.1, half + 1.5, half + 2.0):
            for k in range(16):
                ang = 2 * math.pi * k / 16
                x, y = cx + rr * math.cos(ang), cy + rr * math.sin(ang)
                if not via_ok(x, y, gnd, own=ref):
                    continue
                for tw in (0.3, 0.2):
                    if track_ok((cx, cy), (x, y), tw, gnd, pad):
                        add_via(x, y, gnd)
                        add_track((cx, cy), (x, y), tw, gnd)
                        placed = True
                        break
                if placed:
                    break
            if placed:
                break
        if placed:
            done += 1
        else:
            print('no GND via for', ref, pad.GetNumber())
    print('prewire: GND vias', len(vias), 'pads stitched', done)


def _seg_pt(a, b, p):
    ax, ay = a
    bx, by = b
    px, py = p
    dx, dy = bx - ax, by - ay
    L = dx * dx + dy * dy
    t = 0 if L == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / L))
    return math.hypot(ax + t * dx - px, ay + t * dy - py)


def _seg_seg(a, b, c, d):
    return min(_seg_pt(a, b, c), _seg_pt(a, b, d), _seg_pt(c, d, a), _seg_pt(c, d, b))
