# -*- coding: utf-8 -*-
"""Attach the user's STEP models to FamilyDeck for the KiCad 3D viewer.

Mechanical-only footprints (no pads, references hidden) carry the models:
  LCD1  touchscreen.step        TFT 2.8" on J1 (front)
  DS1   Display_OLED...step     OLED 0.96" on J2 (front)
  A1    S3.STEP                 ESP32-S3 devboard plugged into J3/J4 (back)
  BZ1   Buzzer.step             buzzer on J7 (back)

J3/J4/J8 keep their normal female-header 3D models so the plugged modules
sit visibly on top of the sockets.  J1/J2/J7 socket models are cleared
because those modules sit flush on the board.

The S3 model pin rows measure 25.44 mm apart while the real devboard / J3-J4
rows are 22.86 mm apart, so the model is squeezed to 22.86/25.44 = 0.899 in
its local X axis and raised 9 mm so the devboard rests on the 8.5 mm female
headers.  J3/J4 are restored to their routed positions (41.43 / 18.57 mm).

Run with KiCad's python: D:/App/KiCad/10.0/bin/python.exe scripts/add_3d_models.py
"""
import os

import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB = os.path.join(ROOT, "FamilyDeck.kicad_pcb")
PREFIX = "${KIPRJMOD}/3D Model/"
LIB = "${KICAD10_3DMODEL_DIR}/Connector_PinSocket_2.54mm.3dshapes/"

# ref, x, y, side, value, model file, offset (mm), rotation (deg), scale
PARTS = [
    ("LCD1", 30.0, 6.0, "F", 'TFT 2.8" ILI9341',
     "touchscreen.step", (24.9, 0.14, 0.0), (90, 180, 0), (1, 1, 1)),
    ("DS1", 30.0, 95.0, "F", "OLED 0.96\" SSD1306",
     "Display_OLED_0.96_128x64.step", (0.0, -12.5, 0.0), (0, 0, 180), (1, 1, 1)),
    ("A1", 30.0, 56.67, "B", "ESP32-S3 DevKit",
     "S3.STEP", (-8.10, 9.28, 9.0), (0, 0, 0), (0.8986, 1, 1)),
    ("BZ1", 7.0, 96.0, "B", "Buzzer",
     "Buzzer.step", (0.0, 0.0, 0.0), (0, 0, 0), (1, 1, 1)),
]

# sockets whose 3D model should show the real female header
RESTORE_SOCKETS = {
    "J3": LIB + "PinSocket_1x22_P2.54mm_Vertical.step",
    "J4": LIB + "PinSocket_1x22_P2.54mm_Vertical.step",
    "J8": LIB + "PinSocket_1x03_P2.54mm_Vertical.step",
}

# J3/J4 must sit back on the routed 22.86 mm pad rows; they were displaced in
# an earlier model round which broke the track fan-out (229 DRC violations).
RESTORE_POSITIONS = {
    "J3": (41.43, 30.0),
    "J4": (18.57, 30.0),
}

# sockets covered by modules that sit flush on the board
CLEAR_SOCKET_MODELS = ("J1", "J2", "J7")

# old mechanical placeholders that are no longer wanted
REMOVE_FOOTPRINTS = ("U1", "IR1")


def main():
    board = pcbnew.LoadBoard(PCB)

    # keep the script idempotent (phase 1: drop old placeholders, save, reload
    # so SWIG footprint wrappers stay valid)
    stale = [fp for fp in board.GetFootprints()
             if fp.GetReference() in {p[0] for p in PARTS} | set(REMOVE_FOOTPRINTS)
             and fp.GetPadCount() == 0]
    if stale:
        for fp in stale:
            board.Remove(fp)
        board.Save(PCB)
        board = pcbnew.LoadBoard(PCB)
        print("removed", len(stale), "old placeholders")

    for ref, (x, y) in RESTORE_POSITIONS.items():
        fp = board.FindFootprintByReference(ref)
        if fp:
            fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
            print("restored position", ref, x, y)

    for ref in CLEAR_SOCKET_MODELS:
        fp = board.FindFootprintByReference(ref)
        if fp:
            fp.Models().clear()

    for ref, filename in RESTORE_SOCKETS.items():
        fp = board.FindFootprintByReference(ref)
        if fp:
            fp.Models().clear()
            m = pcbnew.FP_3DMODEL()
            m.m_Filename = filename
            m.m_Scale = pcbnew.VECTOR3D(1, 1, 1)
            fp.Models().append(m)
            print("restored socket model", ref)

    for ref, x, y, side, value, fn, off, rot, scale in PARTS:
        fp = pcbnew.FOOTPRINT(board)
        fp.SetReference(ref)
        fp.SetValue(value)
        fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
        fp.SetLayer(pcbnew.F_Cu)
        fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        board.Add(fp)
        if side == "B":
            fp.Flip(fp.GetPosition(), False)

        m = pcbnew.FP_3DMODEL()
        m.m_Filename = PREFIX + fn
        m.m_Offset = pcbnew.VECTOR3D(*off)
        m.m_Rotation = pcbnew.VECTOR3D(*rot)
        m.m_Scale = pcbnew.VECTOR3D(*scale)
        fp.Models().append(m)
        print("added", ref, side, fn)

    board.Save(PCB)
    print("saved", PCB)


if __name__ == "__main__":
    main()
