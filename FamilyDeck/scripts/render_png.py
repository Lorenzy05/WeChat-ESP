# -*- coding: utf-8 -*-
"""Quick PNG renderer of the board for visual inspection."""
import os, math
import pcbnew
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
b = pcbnew.LoadBoard(os.path.join(ROOT, "FamilyDeck.kicad_pcb"))
T = pcbnew.ToMM
S = 8  # px per mm
W, H = int(60 * S), int(126 * S)

def px(x, y, mirror=False):
    if mirror:
        return (W - x * S, y * S)
    return (x * S, y * S)

def render(mirror=False, fname="view.png"):
    img = Image.new("RGB", (W, H), (250, 250, 250))
    d = ImageDraw.Draw(img)
    # board
    d.rectangle([0, 0, W - 1, H - 1], fill=(40, 90, 60))
    # zones as slightly lighter
    # tracks
    for t in b.GetTracks():
        if t.Type() == pcbnew.PCB_VIA_T:
            x, y = T(t.GetPosition().x), T(t.GetPosition().y)
            x0, y0 = px(x, y, mirror)
            r = max(2, int(0.4 * S))
            d.ellipse([x0 - r, y0 - r, x0 + r, y0 + r], fill=(220, 180, 60))
            continue
        w = max(1, int(T(t.GetWidth()) * S))
        layer = t.GetLayer()
        color = (200, 60, 60) if layer == pcbnew.F_Cu else (60, 90, 200)
        a = (T(t.GetStart().x), T(t.GetStart().y))
        c = (T(t.GetEnd().x), T(t.GetEnd().y))
        d.line([px(*a, mirror=mirror), px(*c, mirror=mirror)], fill=color, width=w)
    # pads
    for fp in b.GetFootprints():
        for p in fp.Pads():
            sz = p.GetSize()
            x, y = T(p.GetPosition().x), T(p.GetPosition().y)
            x0, y0 = px(x, y, mirror)
            r = max(2, int(max(T(sz.x), T(sz.y)) / 2 * S))
            d.ellipse([x0 - r, y0 - r, x0 + r, y0 + r], fill=(230, 200, 90), outline=(120, 100, 30))
            dr = max(1, int(max(T(p.GetDrillSize().x), T(p.GetDrillSize().y)) / 2 * S))
            if dr:
                d.ellipse([x0 - dr, y0 - dr, x0 + dr, y0 + dr], fill=(30, 30, 30))
    # silk texts
    font = None
    for cand in (r"C:/Windows/Fonts/consola.ttf", r"C:/Windows/Fonts/arial.ttf"):
        if os.path.exists(cand):
            font = cand
            break
    for it in b.GetDrawings():
        if it.Type() != pcbnew.PCB_TEXT_T:
            continue
        lay = it.GetLayer()
        if mirror:
            if lay != pcbnew.B_SilkS:
                continue
        else:
            if lay != pcbnew.F_SilkS:
                continue
        s = it.GetText()
        x, y = T(it.GetPosition().x), T(it.GetPosition().y)
        size = max(6, int(T(it.GetTextSize().x) * S))
        f = ImageFont.truetype(font, size) if font else ImageFont.load_default()
        ang = it.GetTextAngleDegrees()
        tmp = Image.new("RGBA", (size * (len(s) + 1), size * 2), (0, 0, 0, 0))
        td = ImageDraw.Draw(tmp)
        td.text((0, 0), s, font=f, fill=(255, 255, 255, 255))
        if ang:
            tmp = tmp.rotate(ang, expand=True)
        x0, y0 = px(x, y, mirror)
        img.paste(tmp, (int(x0 - tmp.width / 2), int(y0 - tmp.height / 2)), tmp)
    img.save(os.path.join(ROOT, "temporary", fname))
    print("saved", fname)

render(False, "view_front.png")
render(True, "view_back.png")
