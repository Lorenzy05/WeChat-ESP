# -*- coding: utf-8 -*-
"""A* 2-layer router for the FamilyDeck carrier board.

Strategy:
  - power nets (+5V/+3V3) routed first, preferred on the empty F.Cu
  - signals routed on B.Cu, F.Cu only for crossings (expensive + via cost)
  - failed nets get a second pass routed first (rip-up & retry)

Grid: 0.5 mm, layers F.Cu(0) / B.Cu(1).
Track widths: 0.3 mm signal, 0.5 mm power. Via 0.8/0.4.
Clearance target: 0.30 mm (DRC default 0.2 -> margin for hand edits).
"""
import os, math, heapq
import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB = os.path.join(ROOT, "FamilyDeck.kicad_pcb")

MM = pcbnew.FromMM
def V(x, y): return pcbnew.VECTOR2I(MM(x), MM(y))
to_mm = pcbnew.ToMM

STEP = 0.5
W = int(60 / STEP) + 1     # 121
H = int(126 / STEP) + 1    # 253
CLR = 0.30

POWER_NETS = {"+5V", "+3V3"}
WIDTH = {"+5V": 0.5, "+3V3": 0.5}
VIA_D, VIA_DRILL = 0.8, 0.4


def idx(i, j): return j * W + i


class Obstacle:
    __slots__ = ("x", "y", "r", "net", "layer", "is_pad")  # layer -1 = both
    def __init__(self, x, y, r, net, layer=-1, is_pad=False):
        self.x, self.y, self.r, self.net, self.layer, self.is_pad = x, y, r, net, layer, is_pad


def load_pads(board):
    pads = []
    for fp in board.GetFootprints():
        for p in fp.Pads():
            bb = p.GetBoundingBox()
            w, h = to_mm(bb.GetWidth()), to_mm(bb.GetHeight())
            drill = p.GetDrillSize()
            if p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH:
                r = max(to_mm(drill.x), to_mm(drill.y)) / 2.0
                pads.append((p, to_mm(p.GetPosition().x), to_mm(p.GetPosition().y), r, None, True))
            else:
                r = max(w, h) / 2.0
                # square pads reach further at the corners
                if p.GetShape() in (pcbnew.PAD_SHAPE_RECT, pcbnew.PAD_SHAPE_ROUNDRECT):
                    r = math.hypot(w / 2.0, h / 2.0)
                pads.append((p, to_mm(p.GetPosition().x), to_mm(p.GetPosition().y), r,
                             p.GetNetname() or None, False))
    return pads


def run_pass(order):
    """Route the given net order on a fresh copy of the board. Returns failed nets."""
    board = pcbnew.LoadBoard(PCB)
    pads = load_pads(board)
    net2pads = {}
    obstacles = []
    for p, x, y, r, net, is_npth in pads:
        if is_npth:
            obstacles.append(Obstacle(x, y, r, None, is_pad=True))
            continue
        if net:
            net2pads.setdefault(net, []).append((x, y))
        obstacles.append(Obstacle(x, y, r, net, is_pad=True))

    # start clean: drop any tracks left from a previous routing run
    for t in list(board.GetTracks()):
        board.Remove(t)

    def build_block(net, width):
        blk = [bytearray(W * H), bytearray(W * H)]
        vblk = [bytearray(W * H), bytearray(W * H)]
        halo = width / 2.0 + CLR
        for ob in obstacles:
            same = (ob.net is not None and ob.net == net)
            if same and not ob.is_pad:
                continue  # own copper is legal
            rr = ob.r + halo if not same else -1.0
            vrr = ob.r + CLR + VIA_D / 2.0
            rbox = max(rr, vrr)
            i0, i1 = max(0, int((ob.x - rbox) / STEP)), min(W - 1, int((ob.x + rbox) / STEP) + 1)
            j0, j1 = max(0, int((ob.y - rbox) / STEP)), min(H - 1, int((ob.y + rbox) / STEP) + 1)
            for j in range(j0, j1 + 1):
                dy = j * STEP - ob.y
                base = j * W
                for i in range(i0, i1 + 1):
                    dx = i * STEP - ob.x
                    d2 = dx * dx + dy * dy
                    if ob.layer in (-1, 0):
                        if rr > 0 and d2 <= rr * rr:
                            blk[0][base + i] = 1
                    if ob.layer in (-1, 1):
                        if rr > 0 and d2 <= rr * rr:
                            blk[1][base + i] = 1
                    # vias span both layers: an obstacle on EITHER layer blocks them
                    if d2 <= vrr * vrr:
                        vblk[0][base + i] = 1
                        vblk[1][base + i] = 1
        # board edge keepout: tracks 0.8, vias 1.0
        m = 0.8
        mv = 1.0
        for j in range(H):
            y = j * STEP
            for i in range(W):
                x = i * STEP
                if x < m or x > 60 - m or y < m or y > 126 - m:
                    blk[0][idx(i, j)] = blk[1][idx(i, j)] = 1
                if x < mv or x > 60 - mv or y < mv or y > 126 - mv:
                    vblk[0][idx(i, j)] = vblk[1][idx(i, j)] = 1
        return blk, vblk

    def astar(net, src, dst, width):
        blk, vblk = build_block(net, width)
        si, sj = int(round(src[0] / STEP)), int(round(src[1] / STEP))
        ti, tj = int(round(dst[0] / STEP)), int(round(dst[1] / STEP))
        # start / goal always allowed (own pad)
        for l in (0, 1):
            blk[l][idx(si, sj)] = 0
            blk[l][idx(ti, tj)] = 0
        h0 = (abs(si - ti) + abs(sj - tj))
        start_layer = 0 if net in POWER_NETS else 1
        pq = [(h0, 0, si, sj, start_layer, None)]
        best = {}
        came = {}
        goal = None
        while pq:
            f, g, i, j, l, prev = heapq.heappop(pq)
            key = (i, j, l)
            if key in best and best[key] <= g:
                continue
            best[key] = g
            came[key] = prev
            if (i, j) == (ti, tj):
                goal = key
                break
            for di, dj, c in ((1, 0, 1), (-1, 0, 1), (0, 1, 1), (0, -1, 1),
                              (1, 1, 1.45), (1, -1, 1.45), (-1, 1, 1.45), (-1, -1, 1.45)):
                ni, nj = i + di, j + dj
                if not (0 <= ni < W and 0 <= nj < H):
                    continue
                if blk[l][idx(ni, nj)]:
                    continue
                if net in POWER_NETS:
                    lc = 0.9 if l == 0 else 1.15    # power runs on the empty F.Cu
                else:
                    lc = 1.6 if l == 0 else 0.85    # reserve F.Cu for crossings
                ng = g + c * lc
                nk = (ni, nj, l)
                if nk in best and best[nk] <= ng:
                    continue
                h = abs(ni - ti) + abs(nj - tj)
                heapq.heappush(pq, (ng + h, ng, ni, nj, l, key))
            # via
            if not vblk[l][idx(i, j)]:
                l2 = 1 - l
                ng = g + 5
                nk = (i, j, l2)
                if nk not in best or best[nk] > ng:
                    heapq.heappush(pq, (ng + abs(i - ti) + abs(j - tj), ng, i, j, l2, key))
        if goal is None:
            return None
        path = []
        k = goal
        while k is not None:
            path.append(k)
            k = came[k]
        path.reverse()
        return path

    def path_to_items(path, width):
        items = []
        run = []
        cur_layer = path[0][2]
        def flush():
            nonlocal run
            if len(run) >= 2:
                simp = [run[0]]
                for p in run[1:]:
                    if len(simp) >= 2:
                        ax, ay = simp[-2]
                        bx, by = simp[-1]
                        cx, cy = p
                        if (bx - ax) * (cy - by) == (by - ay) * (cx - bx):
                            simp[-1] = p
                            continue
                    simp.append(p)
                items.append((cur_layer, [(x, y) for x, y in simp], width, "track"))
            run = []
        for (i, j, l) in path:
            if l != cur_layer:
                flush()
                items.append((cur_layer, [(i * STEP, j * STEP)], None, "via"))
                cur_layer = l
                run = [(i * STEP, j * STEP)]
            else:
                run.append((i * STEP, j * STEP))
        flush()
        return items

    def add_track(net_obj, layer, pts, width):
        for a, b in zip(pts, pts[1:]):
            if a == b:
                continue
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(V(*a)); t.SetEnd(V(*b))
            t.SetWidth(MM(width))
            t.SetLayer(pcbnew.F_Cu if layer == 0 else pcbnew.B_Cu)
            t.SetNet(net_obj)
            board.Add(t)

    def add_via(net_obj, pt):
        v = pcbnew.PCB_VIA(board)
        v.SetPosition(V(*pt))
        v.SetWidth(MM(VIA_D)); v.SetDrill(MM(VIA_DRILL))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
        v.SetNet(net_obj)
        board.Add(v)

    failed = []
    for net in order:
        if net not in net2pads:
            continue
        width = WIDTH.get(net, 0.3)
        net_obj = board.FindNet(net)
        if net_obj is None:
            print("!! net not found", net)
            failed.append(net)
            continue
        pts = net2pads[net]
        # Prim chain: connect each remaining pad to the closest connected pad
        connected = [pts[0]]
        remaining = pts[1:]
        ok = True
        while remaining:
            bestpair = None
            for a in connected:
                for b in remaining:
                    d = abs(a[0] - b[0]) + abs(a[1] - b[1])
                    if bestpair is None or d < bestpair[0]:
                        bestpair = (d, a, b)
            _, a, b = bestpair
            path = astar(net, a, b, width)
            if path is None:
                print(f"!! FAILED {net}: {a} -> {b}")
                ok = False
                failed.append(net)
                break
            items = path_to_items(path, width)
            for layer, pl, w, kind in items:
                if kind == "via":
                    add_via(net_obj, pl[0])
                else:
                    add_track(net_obj, layer, pl, w)
            connected.append(b)
            remaining.remove(b)
            # register new copper as obstacle for the other nets
            for layer, pl, w, kind in items:
                if kind == "track":
                    for a2, b2 in zip(pl, pl[1:]):
                        ax, ay = a2; bx, by = b2
                        n = max(1, int(round(math.hypot(bx - ax, by - ay) / 0.25)))
                        for k in range(n + 1):
                            t = k / n
                            obstacles.append(Obstacle(ax + (bx - ax) * t, ay + (by - ay) * t,
                                                      w / 2.0, net, layer))
                else:
                    obstacles.append(Obstacle(pl[0][0], pl[0][1], VIA_D / 2.0, net, -1, True))
        print(("ok   " if ok else "FAIL ") + net, flush=True)

    board.Save(PCB)
    print("saved", PCB)
    return failed


def main():
    board = pcbnew.LoadBoard(PCB)
    net2pads = {}
    for p, x, y, r, net, is_npth in load_pads(board):
        if net and not is_npth:
            net2pads.setdefault(net, []).append((x, y))
    print("nets:", {k: len(v) for k, v in net2pads.items()})

    def span(n):
        pts = net2pads[n]
        return max(abs(a[0] - b[0]) + abs(a[1] - b[1]) for a in pts for b in pts)

    nets = [n for n in net2pads if n != "GND"]
    order = sorted([n for n in nets if n in POWER_NETS], key=span)
    order += sorted([n for n in nets if n not in POWER_NETS], key=span)

    failed = run_pass(order)
    if failed:
        print("retry pass, failed nets first:", failed)
        order2 = failed + [n for n in order if n not in failed]
        failed = run_pass(order2)
    print("FAILED:" if failed else "ALL NETS ROUTED", failed if failed else "")


if __name__ == "__main__":
    main()
