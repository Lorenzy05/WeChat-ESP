# -*- coding: utf-8 -*-
"""Report closest approach between copper items of different nets (same layer)."""
import os, math, itertools
import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
b = pcbnew.LoadBoard(os.path.join(ROOT, "FamilyDeck.kicad_pcb"))
T = pcbnew.ToMM

def seg_dist(p1, p2, p3, p4):
    # approximate: sample p1p2
    best = 1e9
    n = max(2, int(math.hypot(p2[0]-p1[0], p2[1]-p1[1]) / 0.1))
    for k in range(n + 1):
        t = k / n
        x = p1[0] + (p2[0]-p1[0]) * t
        y = p1[1] + (p2[1]-p1[1]) * t
        # distance point to segment p3p4
        ax, ay = p3; bx, by = p4
        dx, dy = bx-ax, by-ay
        L = dx*dx + dy*dy
        if L == 0:
            d = math.hypot(x-ax, y-ay)
        else:
            u = max(0, min(1, ((x-ax)*dx + (y-ay)*dy) / L))
            d = math.hypot(x-(ax+u*dx), y-(ay+u*dy))
        best = min(best, d)
    return best

items = []
for t in b.GetTracks():
    net = t.GetNetname()
    if not net: continue
    layer = t.GetLayer()
    if t.Type() == pcbnew.PCB_VIA_T:
        p = (T(t.GetPosition().x), T(t.GetPosition().y))
        items.append((net, layer, p, p, 0.4, "via"))
    else:
        a = (T(t.GetStart().x), T(t.GetStart().y))
        c = (T(t.GetEnd().x), T(t.GetEnd().y))
        items.append((net, layer, a, c, t.GetWidth()/2, "trk"))

bad = []
for x, y in itertools.combinations(items, 2):
    if x[0] == y[0]: continue
    if x[1] != y[1]: continue
    d = seg_dist(x[2], x[3], y[2], y[3]) - x[4] - y[4]
    if d < 0.22:
        bad.append((d, x, y))
bad.sort(key=lambda z: z[0])
for d, x, y in bad[:25]:
    print(f"{d:.3f}mm  {x[0]} {x[5]} ({x[2][0]:.1f},{x[2][1]:.1f})-({x[3][0]:.1f},{x[3][1]:.1f})  vs  {y[0]} {y[5]} ({y[2][0]:.1f},{y[2][1]:.1f})-({y[3][0]:.1f},{y[3][1]:.1f})")
print("total<0.22:", len(bad))
