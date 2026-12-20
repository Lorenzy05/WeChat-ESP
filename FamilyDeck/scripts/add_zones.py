# -*- coding: utf-8 -*-
"""Add GND zones on both layers and fill them.

KiCad 10.0's pcbnew SWIG bindings corrupt ZONE wrappers when new zones are
added and then iterated in the same process, so creation and filling run in
two separate processes (this script re-invokes itself with --fill).
"""
import os
import subprocess
import sys

import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB = os.path.join(ROOT, "FamilyDeck.kicad_pcb")
MM = pcbnew.FromMM


def create_zones():
    board = pcbnew.LoadBoard(PCB)
    for z in list(board.Zones()):
        board.Remove(z)

    gnd = board.FindNet("GND")
    inset = 0.5
    poly = [(inset, inset), (60 - inset, inset), (60 - inset, 126 - inset), (inset, 126 - inset)]

    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer)
        z.SetNet(gnd)
        z.SetLocalClearance(MM(0.30))
        z.SetMinThickness(MM(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetThermalReliefGap(MM(0.35))
        z.SetThermalReliefSpokeWidth(MM(0.35))
        ps = pcbnew.SHAPE_POLY_SET()
        ps.NewOutline()
        for px, py in poly:
            ps.Append(MM(px), MM(py))
        z.SetOutline(ps)
        board.Add(z)
        print("zone added on layer", layer)

    board.Save(PCB)
    print("saved")


def fill_zones():
    board = pcbnew.LoadBoard(PCB)
    for z in board.Zones():
        z.SetIsFilled(False)

    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())

    names = {pcbnew.F_Cu: "F.Cu", pcbnew.B_Cu: "B.Cu"}
    for z in board.Zones():
        print("filled", names.get(z.GetLayer(), z.GetLayer()), "->", z.IsFilled())

    board.Save(PCB)
    print("saved")


if __name__ == "__main__":
    if "--fill" in sys.argv:
        fill_zones()
    else:
        create_zones()
        sys.exit(subprocess.run([sys.executable, os.path.abspath(__file__), "--fill"]).returncode)
