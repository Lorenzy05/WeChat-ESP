# -*- coding: utf-8 -*-
"""FamilyDeck carrier board - component placement, nets, silkscreen, outline.

Board: 60 x 126 mm, 2 layers, v1.1.
  Front (F.Cu): TFT 1x14 socket (top), OLED 1x4 socket (bottom strip)
  Back  (B.Cu): ESP32-S3 devboard 2x 1x22 sockets, left 1x22 breakout (J5,
                mirrors the devboard GND row 1:1), right 1x16 breakout (J6,
                free row-3 GPIOs + TFT touch lines), buzzer 1x2,
                IR 1x3 (GND-3V3-OUT), 2x power 1x2

v1.1 changes vs v1.0:
  - IR receiver pin order corrected to GND / 3V3 / OUT
  - button headers removed (firmware still supports GPIO1/2/4/5 buttons)
  - edge breakout headers J5/J6 expose all remaining pins + TFT touch

Run with: D:/App/KiCad/10.0/bin/python.exe scripts/build_board.py
"""
import os
import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = os.path.join(ROOT, "FamilyDeck.kicad_pcb")
OUT = BASE  # save in place

FP_DIR = r"D:/App/KiCad/10.0/share/kicad/footprints"

MM = pcbnew.FromMM


def V(x, y):
    return pcbnew.VECTOR2I(MM(x), MM(y))


BOARD_W, BOARD_H = 60.0, 126.0
PITCH = 2.54

# ---------------------------------------------------------------- board init
board = pcbnew.NewBoard(OUT)
board.SetCopperLayerCount(2)

# ---------------------------------------------------------------- nets
NET_NAMES = ["GND", "+5V", "+3V3",
             "GPIO0", "GPIO1", "GPIO2", "GPIO3", "GPIO4", "GPIO5",
             "GPIO6", "GPIO7",
             "GPIO18", "GPIO19", "GPIO20", "GPIO21",
             "GPIO35", "GPIO36", "GPIO37", "GPIO38", "GPIO39",
             "GPIO40", "GPIO41", "GPIO42", "GPIO43", "GPIO44",
             "GPIO45", "GPIO46", "GPIO47", "GPIO48",
             "SDA", "SCL", "IR_RX", "BUZ",
             "LCD_CS", "LCD_RST", "LCD_DC", "LCD_MOSI", "LCD_SCK",
             "LCD_MISO",
             "T_CLK", "T_CS", "T_DIN", "T_DO", "T_IRQ"]
nets = {}
for n in NET_NAMES:
    ni = pcbnew.NETINFO_ITEM(board, n)
    board.Add(ni)
    nets[n] = ni

# ---------------------------------------------------------------- footprints
def place_socket(ref, npins, x0, y0, horizontal, side, netmap):
    """Place a 1xN socket so pad 1 is exactly at (x0,y0).
    horizontal=True: pads run to +x; False: pads run to +y.
    netmap: {pad_number: net_name}"""
    fp = pcbnew.FootprintLoad(
        os.path.join(FP_DIR, "Connector_PinSocket_2.54mm.pretty"),
        f"PinSocket_1x{npins:02d}_P2.54mm_Vertical")
    board.Add(fp)
    fp.SetPosition(V(0, 0))
    if side == "B":
        fp.Flip(V(0, 0), False)
    fp.SetOrientationDegrees(90 if horizontal else 0)
    # check pad2 direction, correct if needed
    p1 = fp.FindPadByNumber("1").GetPosition()
    p2 = fp.FindPadByNumber("2").GetPosition()
    want = (1, 0) if horizontal else (0, 1)
    got = (1 if p2.x > p1.x else (-1 if p2.x < p1.x else 0),
           1 if p2.y > p1.y else (-1 if p2.y < p1.y else 0))
    if got != want:
        fp.SetOrientationDegrees(fp.GetOrientationDegrees() + 180)
        p1 = fp.FindPadByNumber("1").GetPosition()
    # move pad1 to target
    pos = fp.GetPosition()
    fp.SetPosition(pcbnew.VECTOR2I(pos.x + MM(x0) - p1.x, pos.y + MM(y0) - p1.y))
    fp.SetReference(ref)
    fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    # verify
    q1 = fp.FindPadByNumber("1").GetPosition()
    assert abs(q1.x - MM(x0)) < 1000 and abs(q1.y - MM(y0)) < 1000, (ref, q1)
    for num, net in netmap.items():
        pad = fp.FindPadByNumber(str(num))
        assert pad, (ref, num)
        pad.SetNet(nets[net])
    return fp


def place_hole(ref, x, y):
    fp = pcbnew.FootprintLoad(os.path.join(FP_DIR, "MountingHole.pretty"),
                              "MountingHole_3.2mm_M3")
    board.Add(fp)
    fp.SetPosition(V(x, y))
    fp.SetReference(ref)
    fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    return fp

# ---- front side -----------------------------------------------------------
# TFT 1x14, pads y=6, pin1 x=13.49 (module: 50.1 wide, header on short edge)
J1_X, J1_Y = 13.49, 6.0
j1map = {1: "+5V", 2: "GND", 3: "LCD_CS", 4: "LCD_RST", 5: "LCD_DC",
         6: "LCD_MOSI", 7: "LCD_SCK", 8: "+3V3", 9: "LCD_MISO",
         10: "T_CLK", 11: "T_CS", 12: "T_DIN", 13: "T_DO", 14: "T_IRQ"}
place_socket("J1", 14, J1_X, J1_Y, True, "F", j1map)

# OLED 1x4, pads y=95, pin1 x=26.19
J2_X, J2_Y = 26.19, 95.0
place_socket("J2", 4, J2_X, J2_Y, True, "F",
             {1: "+3V3", 2: "GND", 3: "SCL", 4: "SDA"})

# ---- back side ------------------------------------------------------------
# devboard, 2x22 pins, 22.86mm row spacing.
# Viewed from the back (component side of module): 3V3 row on the left.
# In board coords +x appears left in back view -> 3V3 row at x=41.43.
ROW_3V3_X, ROW_GND_X = 41.43, 18.57
ROW_Y0 = 30.0
row_3v3 = {  # pin index -> net
    1: "+3V3", 2: "+3V3",
    4: "GPIO4", 5: "GPIO5",
    6: "GPIO6", 7: "GPIO7",
    8: "SDA", 9: "SCL", 10: "BUZ",
    11: "GPIO18",
    12: "LCD_RST",
    13: "GPIO3",
    14: "GPIO46",
    15: "LCD_DC", 16: "LCD_CS", 17: "LCD_MOSI", 18: "LCD_MISO", 19: "LCD_SCK",
    20: "IR_RX", 21: "+5V", 22: "GND",
}
row_gnd = {  # pin index -> net
    1: "GND",
    2: "GPIO43", 3: "GPIO44",
    4: "GPIO1", 5: "GPIO2",
    6: "GPIO42", 7: "GPIO41", 8: "GPIO40", 9: "GPIO39",
    10: "GPIO38", 11: "GPIO37", 12: "GPIO36", 13: "GPIO35",
    14: "GPIO0", 15: "GPIO45", 16: "GPIO48", 17: "GPIO47",
    18: "GPIO21", 19: "GPIO20", 20: "GPIO19",
    21: "GND", 22: "GND",
}
place_socket("J3", 22, ROW_3V3_X, ROW_Y0, False, "B", row_3v3)
place_socket("J4", 22, ROW_GND_X, ROW_Y0, False, "B", row_gnd)

# breakout headers along the side edges, pin rows aligned with the devboard
# J5 mirrors J4 (GND row) pin for pin -> straight 12 mm traces for all 22
# J6 breaks out the free row-3 GPIOs + the five TFT touch lines
J5_X, J5_Y0 = 6.5, ROW_Y0
place_socket("J5", 22, J5_X, J5_Y0, False, "B", dict(row_gnd))

J6_X, J6_Y0 = 53.5, ROW_Y0
j6map = {1: "T_CLK", 2: "T_CS", 3: "T_DIN", 4: "T_DO", 5: "T_IRQ",
         6: "GPIO4", 7: "GPIO5", 8: "GPIO6", 9: "GPIO7",
         10: "GPIO18", 11: "GPIO3", 12: "GPIO46",
         13: "GND", 14: "+3V3", 15: "+5V", 16: "GND"}
place_socket("J6", 16, J6_X, J6_Y0, False, "B", j6map)

# buzzer, IR (GND-3V3-OUT), power headers (parallel)
place_socket("J7", 2, 7.0, 96.0, False, "B", {1: "BUZ", 2: "GND"})
place_socket("J8", 3, 53.0, 96.0, False, "B",
             {1: "GND", 2: "+3V3", 3: "IR_RX"})
place_socket("J9", 2, 7.0, 106.0, False, "B", {1: "+5V", 2: "GND"})
place_socket("J10", 2, 53.0, 106.0, False, "B", {1: "+5V", 2: "GND"})

# mounting holes
for i, (hx, hy) in enumerate([(4, 4), (56, 4), (4, 122), (56, 122)], 1):
    place_hole(f"H{i}", hx, hy)

# ---------------------------------------------------------------- outline
def seg(x1, y1, x2, y2):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetLayer(pcbnew.Edge_Cuts)
    s.SetStart(V(x1, y1))
    s.SetEnd(V(x2, y2))
    s.SetWidth(MM(0.1))
    board.Add(s)


seg(0, 0, BOARD_W, 0)
seg(BOARD_W, 0, BOARD_W, BOARD_H)
seg(BOARD_W, BOARD_H, 0, BOARD_H)
seg(0, BOARD_H, 0, 0)

# ---------------------------------------------------------------- silk text
def text(s, x, y, layer, size=0.8, angle=0, bold_mm=0.12):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(V(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(MM(size), MM(size)))
    t.SetTextThickness(MM(bold_mm))
    t.SetTextAngleDegrees(angle)
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)
    return t


# front: per-pin names on TFT + OLED headers (visible while assembling)
tft_names = ["VCC", "GND", "CS", "RST", "DC", "MOSI", "SCK", "3V3", "MISO",
             "T_CLK", "T_CS", "T_DIN", "T_DO", "T_IRQ"]
for i, name in enumerate(tft_names):
    text(name, J1_X + i * PITCH, J1_Y + 6.2, pcbnew.F_SilkS, 0.65, 90)
    text(str(i + 1), J1_X + i * PITCH, J1_Y + 17.2, pcbnew.F_SilkS, 0.65, 90)
oled_names = ["VCC", "GND", "SCL", "SDA"]
for i, name in enumerate(oled_names):
    text(name, J2_X + i * PITCH, J2_Y + 5.8, pcbnew.F_SilkS, 0.65, 90)
    text(str(i + 1), J2_X + i * PITCH, J2_Y + 12.2, pcbnew.F_SilkS, 0.65, 90)
text("J1  TFT ILI9341 2.8\"", 30, 90.8, pcbnew.F_SilkS, 0.9)
text("FamilyDeck v1.1", 30, 3.0, pcbnew.F_SilkS, 1.0)

# back: devboard pin legend
row3_names = ["3V3", "3V3", "RST", "IO4", "IO5", "IO6", "IO7", "IO15", "IO16",
              "IO17", "IO18", "IO8", "IO3", "IO46", "IO9", "IO10", "IO11",
              "IO12", "IO13", "IO14", "5VIN", "GND"]
rowg_names = ["GND", "IO43", "IO44", "IO1", "IO2", "IO42", "IO41", "IO40",
              "IO39", "IO38", "IO37", "IO36", "IO35", "IO0", "IO45", "IO48",
              "IO47", "IO21", "IO20", "IO19", "GND", "GND"]
for i, name in enumerate(row3_names):
    y = ROW_Y0 + i * PITCH
    text(name, ROW_3V3_X - 3.4, y, pcbnew.B_SilkS, 0.65, 90)
for i, name in enumerate(rowg_names):
    y = ROW_Y0 + i * PITCH
    text(name, ROW_GND_X + 3.4, y, pcbnew.B_SilkS, 0.65, 90)

# back: breakout header pin names (outside the board, next to each pad)
def short_name(net):
    return {"+5V": "5V", "+3V3": "3V3"}.get(net, net.replace("GPIO", "IO"))


for i in range(22):
    text(short_name(row_gnd[i + 1]), 2.3, ROW_Y0 + i * PITCH,
         pcbnew.B_SilkS, 0.6)
for i in range(16):
    text(short_name(j6map[i + 1]), 57.2, J6_Y0 + i * PITCH,
         pcbnew.B_SilkS, 0.6)
text("J5", 2.3, 27.2, pcbnew.B_SilkS, 0.7)
text("J6", 57.2, 27.2, pcbnew.B_SilkS, 0.7)

# back: small connector legends
text("BUZ+", 4.4, 97.2, pcbnew.B_SilkS, 0.65, 90)
text("GND", 4.4, 99.8, pcbnew.B_SilkS, 0.6, 90)
text("J7", 9.6, 98.4, pcbnew.B_SilkS, 0.6, 90)
text("GND", 50.4, 97.2, pcbnew.B_SilkS, 0.65, 90)
text("3V3", 50.4, 99.9, pcbnew.B_SilkS, 0.65, 90)
text("OUT", 50.4, 102.5, pcbnew.B_SilkS, 0.65, 90)
text("J8 IR", 56.4, 99.8, pcbnew.B_SilkS, 0.6, 90)
text("+5V", 4.4, 107.2, pcbnew.B_SilkS, 0.65, 90)
text("GND", 4.4, 109.8, pcbnew.B_SilkS, 0.6, 90)
text("J9", 9.6, 108.4, pcbnew.B_SilkS, 0.6, 90)
text("+5V", 50.4, 107.2, pcbnew.B_SilkS, 0.65, 90)
text("GND", 50.4, 109.8, pcbnew.B_SilkS, 0.6, 90)
text("J10", 56.4, 108.4, pcbnew.B_SilkS, 0.6, 90)

# back: title + tables
text("NUANJIA FamilyDeck PCB v1.1", 30, 9.0, pcbnew.B_SilkS, 1.0)
text("TFT J1: 1VCC 2GND 3CS 4RST 5DC", 30, 19.0, pcbnew.B_SilkS, 0.6)
text("6MOSI 7SCK 8LED 9MISO 10-14 TOUCH", 30, 21.2, pcbnew.B_SilkS, 0.6)
text("OLED J2: 1VCC 2GND 3SCL 4SDA", 30, 23.4, pcbnew.B_SilkS, 0.6)
text("ANT -> this end of devboard", 30, 26.5, pcbnew.B_SilkS, 0.6)
text("J5 mirrors J4 (GND row) pin for pin", 30, 113.8, pcbnew.B_SilkS, 0.6)
text("J6: spare IO + touch, 14=3V3 15=5V", 30, 116.0, pcbnew.B_SilkS, 0.6)
text("IR J8: 1GND 2VCC 3OUT", 30, 118.2, pcbnew.B_SilkS, 0.6)

# fab-friendly silk minimums (JLCPCB: 0.6 mm text height / 0.10 mm line)
ds = board.GetDesignSettings()
ds.m_MinSilkTextHeight = MM(0.6)
ds.m_MinSilkTextThickness = MM(0.08)

board.Save(OUT)
print("saved", OUT)
print("footprints:", board.GetFootprints().__len__())
