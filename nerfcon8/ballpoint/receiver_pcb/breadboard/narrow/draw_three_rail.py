"""Generate the one-page BallPoint build diagram for the three-rail breadboard."""

from collections import defaultdict
from pathlib import Path

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import letter
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas


OUTPUT = Path(__file__).with_name("BallPoint_Three_Rail_Wiring.pdf")
ESP_LEFT = "CLK SD0 SD1 15 2 0 4 16 17 5 18 19 GND 21 RX TX 22 23 GND".split()
ESP_RIGHT = "5V CMD SD3 SD2 13 GND 12 14 27 26 25 33 32 35 34 VN VP EN 3V3".split()
DRV_LEFT = "IN4 IN3 GND VCC IN2 IN1".split()
DRV_RIGHT = "EEP OUT1 OUT2 OUT3 OUT4 ULT".split()
DRV_FIRST_ROW = 7
DF_LEFT = "VCC RX TX DAC_R DAC_L SPK GND SPK".split()
DF_RIGHT = "BUSY USB− USB+ AD2 AD1 IO2 GND IO1".split()
DF_FIRST_ROW = 18

COLS = dict(zip("JIHGFEDCBA", (7, 8, 9, 10, 11, 14, 15, 16, 17, 18), strict=True))
RAILS = {"L-": -0.55, "L+": 0.45, "M-": 3.25, "M+": 4.25, "R-": 20.65, "R+": 21.65}
RAIL_HOLES = tuple(row - 0.5 for row in range(1, 30) if row % 6)
# Each grid is at exact pitch. The separation and rail offsets come from the photo.
BOARD_TOP = {"T": 0, "B": 32.33}

COLORS = {
    "5V": "#bb3527", "STACK_VDD": "#bb3527", "3V3": "#1e61ad", "GND": "#236650", "SDA": "#037383",
    "SCL": "#703db0", "ENC": "#9b3178", "PWM": "#b65a05", "SW": "#5355a4",
    "LAMP": "#a07900", "STACK": "#ad3b19", "PIX": "#6d4685", "RESET": "#526379",
    "M1": "#444951", "M2": "#747e8e", "IR": "#8c5533", "EEP": "#806e4e",
    "DF_RX": "#216585", "DF_CMD": "#216585", "DF_TX": "#4b6e28",
    "AUX_L": "#376876", "AUX_R": "#754c4b",
}
INK = "#152a3b"
MUTED = "#4c6071"
DX = DY = 72 * 0.1
X, Y = 228, 113
PAGE_H = letter[1]

# Each tuple gives a board socket, cable label and electrical net. KEY marks a
# bare position. INT has a header pin but no wire.
HEADERS = {
    "I2C": [[(f"T:{col}{row:02}", label, net) for row, label, net in (
        (9, "GND", "GND"), (8, "3.3 V", "3V3"), (7, "SDA  GPIO21", "SDA"),
        (6, "SCL  GPIO22", "SCL"))] for col in "IHG"],
    "Local switch": [[("T:I04", "Switch  GPIO27", "SW"), ("T:I03", "GND", "GND"),
                      ("T:I02", "KEY", None)]],
    "Reset switch": [[("T:C03", "EN", "RESET"), ("T:C02", "GND", "GND")]],
    "Color sensor": [[("T:C10", "LED  GPIO26", "LAMP"), ("T:C09", "INT (leave open)", None),
                      ("T:C08", "SDA  GPIO21", "SDA"), ("T:C07", "SCL  GPIO22", "SCL"),
                      ("T:C06", "3.3 V  A", "3V3"), ("T:C05", "GND", "GND"),
                      ("T:C04", "3.3 V  B", "3V3")]],
    "Optical encoder": [[("B:I30", "IR anode", "IR"), ("B:I29", "RX  GPIO35", "ENC"),
                         ("B:I28", "GND", "GND"), ("B:I27", "KEY", None)]],
    "Stack NeoPixels": [[("B:I26", "5 V via D1", "STACK_VDD"), ("B:I25", "DIN  GPIO18", "STACK_DIN"),
                         ("B:I24", "GND", "GND"), ("B:I23", "KEY", None)]],
    "Ball NeoPixel": [[("B:I22", "5 V", "5V"), ("B:I21", "DIN  GPIO23", "PIX_DIN"),
                       ("B:I20", "GND", "GND"), ("B:I19", "KEY", None)]],
    "Power bank": [[("T:L+01", "5 V IN", "5V"), ("T:L-01", "GND", "GND")]],
    "3.5 mm audio jack": [[("B:A30", "Tip / left / DAC_L", "AUX_L"),
                           ("B:A29", "Ring / right / DAC_R", "AUX_R"),
                           ("B:A28", "Sleeve / GND", "GND"), ("B:A27", "KEY", None)]],
    "Motor": [[("B:A10", "Motor lead 1  /  OUT1", "M1"), ("B:A09", "Motor lead 2  /  OUT2", "M2"),
               ("B:A08", "KEY", None)]],
}
HEADER_IDS = {
    "Power bank": ("J1",), "I2C": ("J2", "J3", "J4"), "Local switch": ("J5",),
    "Color sensor": ("J6",), "Optical encoder": ("J7",), "Stack NeoPixels": ("J8",),
    "Ball NeoPixel": ("J9",), "3.5 mm audio jack": ("J10",), "Motor": ("J11",),
    "Reset switch": ("J12",),
}

ESP_USES = {
    ("I", "16"): ("Tile UART RX (opt.)", None), ("I", "18"): ("Stack NeoPixel DIN", "STACK"),
    ("I", "21"): ("I2C SDA", "SDA"), ("I", "22"): ("I2C SCL", "SCL"),
    ("I", "23"): ("Ball NeoPixel DIN", "PIX"),
    ("A", "5V"): ("5 V supply in", "5V"), ("A", "27"): ("Local switch", "SW"),
    ("A", "26"): ("Color sensor LED", "LAMP"), ("A", "25"): ("HW-627 IN1 PWM", "PWM"),
    ("A", "33"): ("UART RX from DFPlayer TX", "DF_TX"), ("A", "32"): ("UART TX to DFPlayer RX", "DF_CMD"),
    ("A", "35"): ("Optical encoder RX", "ENC"), ("A", "34"): ("Bench pot only", None),
    ("A", "EN"): ("Reset switch J12", "RESET"), ("A", "3V3"): ("3.3 V rail feed", "3V3"),
}

# Wire endpoints are exact. Bend coordinates are illustrative, in board-grid units.
WIRES = []


def point(address):
    board, terminal = address.split(":")
    slot = int(terminal[-2:])
    if terminal[:-2] in RAILS:
        return RAILS[terminal[:-2]], BOARD_TOP[board] + RAIL_HOLES[slot - 1]
    return COLS[terminal[0]], BOARD_TOP[board] + 30 - slot


def wire(net, start, end, *bends):
    WIRES.append((net, start, end, bends))


def run(net, start, end, lane):
    sy, ey = point(start)[1], point(end)[1]
    wire(net, start, end, (lane, sy + 0.32), (lane, ey - 0.38))


for rail in RAILS:
    net = "GND" if rail.endswith("-") else "5V" if rail == "L+" else "3V3"
    wire(net, f"T:{rail}25", f"B:{rail}01")

wire("GND", "T:J18", "T:M-10")
wire("3V3", "T:B12", "T:R+17", (18.58, 18.9), (20.0, 19.25))
wire("5V", "T:L+02", "T:C30", (1.3, 1.02), (1.3, -0.57), (15.7, -0.57))
wire("GND", "B:M-25", "B:R-25", (3.5, 62.75), (20.4, 62.75))
wire("3V3", "B:M+25", "B:R+25", (4.63, 63.3), (21.27, 63.3))
wire("GND", "B:L-23", "B:M-23", (-0.13, 59.35), (2.9, 59.35))

run("PWM", "T:E20", "B:J02", 6.42)
run("SW", "T:E22", "T:F04", 11.51)
run("SDA", "T:F17", "T:D08", 11.99)
run("SCL", "T:F14", "T:D07", 12.33)
run("ENC", "T:E17", "B:F29", 12.69)
run("STACK", "T:F20", "B:D25", 13.05)
run("PIX", "T:F13", "B:D21", 13.41)
run("LAMP", "T:E21", "T:E10", 13.77)
run("RESET", "T:E13", "T:E03", 14.52)
run("DF_CMD", "T:C18", "T:D11", 15.35)
run("DF_RX", "T:J11", "B:J17", 5.45)
run("DF_TX", "T:E19", "B:H16", 5.94)

wire("GND", "T:M-18", "T:J09")
wire("3V3", "T:M+19", "T:J08")
wire("SDA", "T:F07", "T:E08")
wire("SCL", "T:F06", "T:E07")
wire("3V3", "T:R+19", "T:B06")
wire("GND", "T:R-20", "T:B05")
wire("3V3", "T:R+21", "T:B04")
wire("GND", "T:M-23", "T:J03")
wire("GND", "T:R-24", "T:B02")

wire("GND", "B:M-21", "B:I05")
wire("5V", "B:L+23", "B:I04")
wire("GND", "B:M-24", "B:I03")
wire("M1", "B:B06", "B:B10", (17.65, 55.95), (17.65, 52.72))
wire("M2", "B:B05", "B:C09", (16.55, 57.0), (16.55, 53.6))
wire("GND", "B:M-03", "B:J28")
wire("GND", "B:L-06", "B:J24")
wire("5V", "B:L+08", "B:J22")
wire("GND", "B:L-09", "B:J20")
wire("5V", "B:L+12", "B:I18")
wire("GND", "B:M-16", "B:I12")
wire("AUX_L", "B:F14", "B:B30", (14.5, 48.65), (14.5, 32.7))
wire("AUX_R", "B:F15", "B:B29", (15.0, 47.65), (15.0, 33.7))
wire("GND", "B:F12", "B:B28", (15.5, 50.65), (15.5, 34.7))

# Resistors are direct socket-to-socket links. R5, R6 and R7 are conditional.
RESISTORS = [
    ("470 Ω", "B:M+02", "B:J30", "3V3", "IR", False),
    ("10 kΩ", "B:M+03", "B:J29", "3V3", "ENC", False),
    ("330 Ω", "B:E25", "B:F25", "STACK", "STACK_DIN", False),
    ("330 Ω", "B:E21", "B:F21", "PIX", "PIX_DIN", False),
    ("4.7 kΩ", "T:R+18", "T:B08", "3V3", "SDA", True),
    ("4.7 kΩ", "T:R+20", "T:B07", "3V3", "SCL", True),
    ("47 kΩ", "B:R+20", "B:B07", "3V3", "EEP", True),
    ("1 kΩ", "T:E11", "T:F11", "DF_CMD", "DF_RX", False),
]
CAPACITOR = ("B:L+19", "B:L-19")
STACK_DIODE = ("B:L+05", "B:J26")  # Anode, then banded cathode.


def socket_group(address):
    board, terminal = address.split(":")
    if terminal[:-2] in RAILS:
        return board, terminal[:-2]
    return board, "left" if terminal[0] in "JIHGF" else "right", int(terminal[-2:])


def validate():
    """Check physical socket occupancy and all intended connections by strip."""
    parent = {}
    occupied = set()
    terminals = defaultdict(set)

    def root(group):
        while group in parent:
            group = parent[group]
        return group

    def register(address, net):
        assert address not in occupied, f"Two leads in {address}"
        occupied.add(address)
        if net:
            terminals[net].add(socket_group(address))

    for board in BOARD_TOP:
        for rail in RAILS:
            net = "GND" if rail.endswith("-") else "5V" if rail == "L+" else "3V3"
            terminals[net].add((board, rail))
    for col, pins in (("I", ESP_LEFT), ("A", ESP_RIGHT)):
        for i, pin in enumerate(pins):
            net = ESP_USES.get((col, pin), (None, None))[1]
            if col == "I" and i == 12:
                net = "GND"
            register(f"T:{col}{30-i:02}", net)
    drv_nets = {"GND": "GND", "VCC": "5V", "IN2": "GND", "IN1": "PWM",
                "EEP": "EEP", "OUT1": "M1", "OUT2": "M2"}
    for col, pins in (("H", DRV_LEFT), ("D", DRV_RIGHT)):
        for i, pin in enumerate(pins):
            register(f"B:{col}{DRV_FIRST_ROW-i:02}", drv_nets.get(pin))
    df_nets = ("5V", "DF_RX", "DF_TX", "AUX_R", "AUX_L", None, "GND", None)
    for i, net in enumerate(df_nets):
        register(f"B:G{DF_FIRST_ROW-i:02}", net)
        register(f"B:B{DF_FIRST_ROW-i:02}", None)
    for strips in HEADERS.values():
        for strip in strips:
            for address, _, net in strip:
                register(address, net)
    for net, start, end, _ in WIRES:
        register(start, net)
        register(end, net)
        a, b = root(socket_group(start)), root(socket_group(end))
        if a != b:
            parent[a] = b
    for _, start, end, a, b, _ in RESISTORS:
        register(start, a)
        register(end, b)
    register(CAPACITOR[0], "5V")
    register(CAPACITOR[1], "GND")
    register(STACK_DIODE[0], "5V")
    register(STACK_DIODE[1], "STACK_VDD")
    seen = {}
    for net, groups in terminals.items():
        roots = {root(group) for group in groups}
        assert len(roots) == 1, f"Open {net}: {roots}"
        node = roots.pop()
        assert node not in seen, f"Short: {net}, {seen.get(node)}"
        seen[node] = net


def xy(grid):
    x, y = grid
    return X + x * DX, Y + y * DY


def line(pdf, points, color, width=1, dash=None):
    pdf.setStrokeColor(HexColor(color))
    pdf.setLineWidth(width)
    pdf.setLineCap(1)
    pdf.setLineJoin(1)
    pdf.setDash(dash or [])
    path = pdf.beginPath()
    x0, y0 = points[0]
    path.moveTo(x0, PAGE_H - y0)
    for x, y in points[1:]:
        path.lineTo(x, PAGE_H - y)
    pdf.drawPath(path)
    pdf.setDash([])


def label(pdf, x, y, value, size=8.5, color=INK, bold=False, align="left"):
    pdf.setFont("WiringBold" if bold else "WiringRegular", size)
    pdf.setFillColor(HexColor(color))
    draw = {"left": pdf.drawString, "right": pdf.drawRightString, "center": pdf.drawCentredString}[align]
    draw(x, PAGE_H - y - size * 0.32, value)


def rect(pdf, x, y, width, height, fill, stroke=None, radius=0):
    pdf.setFillColor(HexColor(fill))
    pdf.setStrokeColor(HexColor(stroke or fill))
    pdf.setLineWidth(0.55)
    if radius:
        pdf.roundRect(x, PAGE_H - y - height, width, height, radius, stroke=1, fill=1)
    else:
        pdf.rect(x, PAGE_H - y - height, width, height, stroke=1, fill=1)


def circle(pdf, x, y, radius, fill, stroke=None, weight=0.55):
    pdf.setFillColor(HexColor(fill))
    pdf.setStrokeColor(HexColor(stroke or fill))
    pdf.setLineWidth(weight)
    pdf.circle(x, PAGE_H - y, radius, stroke=1, fill=1)


def draw_stock(pdf):
    for board, y in BOARD_TOP.items():
        x0, y0 = xy((-1.8, y - 1.2))
        height = 32.1 * DY
        rect(pdf, x0, y0, 24.9 * DX, height, "#f8fafb", "#9faeb8", 4)
        center, _ = xy((12.5, y))
        rect(pdf, center - 5.7, y0 + 1, 11.4, height - 2, "#e9eef3")
        for row in range(30, 0, -1):
            py = xy((0, y + 30 - row))[1]
            for start, end in ((7, 11), (14, 18)):
                line(pdf, [(xy((start, 0))[0], py), (xy((end, 0))[0], py)], "#d2dce3", 0.65)
            for col in COLS:
                px = xy((COLS[col], 0))[0]
                rect(pdf, px - 0.95, py - 0.95, 1.9, 1.9, "#ffffff", "#a1afba", 0.2)
            for gx in (6.1, 18.98):
                label(pdf, xy((gx, 0))[0], py, str(row), 4.9, MUTED, align="center")
        for col, x in COLS.items():
            px, py = xy((x, y - 1.06))
            label(pdf, px, py, col, 5.7, bold=True, align="center")
        for rail, x in RAILS.items():
            color = COLORS["GND" if rail[-1] == "-" else "5V" if rail == "L+" else "3V3"]
            px, py = xy((x, y))
            line(pdf, [(px, py + RAIL_HOLES[0] * DY), (px, py + RAIL_HOLES[-1] * DY)], color, 0.72)
            for row in RAIL_HOLES:
                circle(pdf, px, py + row * DY, 1.25, "#ffffff", color)
            label(pdf, px, py - 7.7, "+" if rail[-1] == "+" else "−", 5.9, color, True, "center")


def draw_module(pdf, board, left, right, first_row, pins_l, pins_r, name):
    x1, y1 = xy(point(f"{board}:{left}{first_row:02}"))
    x2, y2 = xy(point(f"{board}:{right}{first_row-len(pins_r)+1:02}"))
    rect(pdf, x1 - 4, y1 - 4.1, x2 - x1 + 8, y2 - y1 + 8.2, "#293b4a", "#182933", 4)
    if board == "T":
        rect(pdf, (x1 + x2) / 2 - 8, y1 - 13, 16, 9.6, "#dee6ec", "#8b9aa5", 2)
        label(pdf, (x1 + x2) / 2, y1 - 8, "USB", 5.4, INK, True, "center")
        rect(pdf, x1 + 14, y1 + 59, x2 - x1 - 28, 52, "#b8c7d2", "#dde7ef", 3)
        label(pdf, (x1 + x2) / 2, y1 + 27, name, 10.5, "#ffffff", True, "center")
    elif name == "DFPlayer":
        rect(pdf, x1 + 10, y1 + 12, x2 - x1 - 20, y2 - y1 - 8, "#afbecb", "#dce7ee", 1.1)
        label(pdf, (x1 + x2) / 2, y2 - 1, "SD slot ↓", 5.0, INK, True, "center")
    for x, pins, direction in ((x1, pins_l, 1), (x2, pins_r, -1)):
        for i, pin in enumerate(pins):
            y = y1 + i * DY
            if name == "DFPlayer" and i == 0 and direction == 1:
                rect(pdf, x - 1.6, y - 1.6, 3.2, 3.2, "#f2d69a", "#778c99")
            else:
                circle(pdf, x, y, 1.65, "#d8e0e6", "#778c99")
            if name != "DFPlayer":
                label(pdf, x + direction * 3.6, y, pin, 4.9, "#ffffff",
                      align="left" if direction == 1 else "right")


def draw_wire(pdf, net, start, end, bends):
    color = COLORS[net]
    coords = [xy(p) for p in (point(start), *bends, point(end))]
    line(pdf, coords, "#ffffff", 2.55)
    line(pdf, coords, color, 1.16 if net not in ("5V", "GND", "M1", "M2") else 1.6)
    for x, y in (coords[0], coords[-1]):
        circle(pdf, x, y, 1.46, "#ffffff", color, 0.78)


def axial(pdf, index, value, start, end, optional):
    x1, y1 = xy(point(start))
    x2, y2 = xy(point(end))
    color = "#84612e"
    line(pdf, [(x1, y1), (x2, y2)], "#ffffff", 3.0)
    line(pdf, [(x1, y1), (x2, y2)], color, 1.25, [2.3, 2.0] if optional else None)
    for x, y in ((x1, y1), (x2, y2)):
        circle(pdf, x, y, 1.8, "#ffffff", color, 0.9)
    x, y = (x1 + x2) / 2, (y1 + y2) / 2
    text = f"R{index}" if optional else value
    width = 13 if optional else 19
    rect(pdf, x - width / 2, y - 3.3, width, 6.6, "#fff2d7", color, 1.5)
    label(pdf, x, y, text, 5.1, "#68491a", True, "center")


def draw_stack_diode(pdf):
    anode, cathode = STACK_DIODE
    draw_wire(pdf, "5V", anode, cathode, ())
    x1, y1 = xy(point(anode))
    x2, y2 = xy(point(cathode))
    x, y = (x1 + x2) / 2, (y1 + y2) / 2
    rect(pdf, x - 10, y - 3.4, 20, 6.8, INK, INK, 1.4)
    line(pdf, [(x + 6, y - 2.9), (x + 6, y + 2.9)], "#ffffff", 1.35)
    label(pdf, x - 1.5, y, "D1", 5.75, "#ffffff", True, "center")


def draw_headers(pdf):
    for strips in HEADERS.values():
        for strip in strips:
            xs, ys = zip(*(xy(point(address)) for address, _, _ in strip), strict=True)
            rect(pdf, min(xs) - 2.65, min(ys) - 2.65, max(xs) - min(xs) + 5.3, max(ys) - min(ys) + 5.3,
                 "#deedf0", "#73949e", 1.2)
            for i, (address, text, _) in enumerate(strip):
                px, py = xy(point(address))
                if text == "KEY":
                    circle(pdf, px, py, 1.6, "#ffffff", "#5e7c87", 0.65)
                elif i == 0:
                    rect(pdf, px - 1.8, py - 1.8, 3.6, 3.6, INK, "#ffffff", 0.3)
                else:
                    circle(pdf, px, py, 1.65, INK, "#ffffff", 0.55)


def draw_header_refs(pdf):
    for title, strips in HEADERS.items():
        for ref, strip in zip(HEADER_IDS[title], strips, strict=True):
            px, py = xy(point(strip[0][0]))
            size, width = 5.75, 14 if len(ref) == 2 else 17
            if title == "Power bank":
                x, y = px - 22.5, py + 5.8
                leader = [(x + width / 2, y), (px - DX - 4, py)]
            elif title == "I2C":
                x, y = px, py - 5.8
                size, width = 5.0, 7
                leader = []
            elif title == "Color sensor":
                x, y = px - 3, py - 6.7
                leader = [(x, y + 3.5), (px - 1.5, py - 2.8)]
            elif title == "Reset switch":
                x, y = px + 12.5, py + 0.5
                leader = [(x - width / 2, y), (px + 2.8, py)]
            elif title in ("3.5 mm audio jack", "Motor"):
                x, y = px + 10.5, py - 6.2
                leader = [(x - width / 2, y), (px + 2.5, py - 2.8)]
            else:
                x, y = px + 13.2, py - 0.9
                leader = [(x - width / 2, y), (px + 3, py)]
            if leader:
                line(pdf, leader, "#4e7179", 0.65)
            rect(pdf, x - width / 2, y - 3.4, width, 6.8, "#e9f4f2", "#71999c", 1.4)
            label(pdf, x, y, ref, size, "#17474d", True, "center")


def chip(pdf, x, y, value, net, width=51):
    color = COLORS.get(net, MUTED)
    rect(pdf, x, y - 5, width, 10, "#f0f4f8", "#d6e0e8", 2)
    label(pdf, x + width / 2, y, value, 7.8, color, True, "center")


def section(pdf, x, y, title, width=172):
    label(pdf, x, y, title, 9.4, INK, True)
    line(pdf, [(x, y + 8), (x + width, y + 8)], "#dce5ec", 0.65)


def gpio_labels(pdf):
    for col, pins, left in (("I", ESP_LEFT, True), ("A", ESP_RIGHT, False)):
        x = 26 if left else 412
        label(pdf, x, 104, "ESP32 LEFT HEADER" if left else "ESP32 RIGHT HEADER", 8.5, INK, True)
        prior = 140 if left else 107
        for i, pin in enumerate(pins):
            entry = ESP_USES.get((col, pin))
            if col == "I" and pin == "GND" and i == 12:
                entry = ("Common ground", "GND")
            if not entry:
                continue
            use, net = entry
            py = xy((0, i))[1]
            y = max(py - (16 if not left and i >= 8 else 0), prior + 12)
            prior = y
            name = f"GPIO{pin}" if pin.isdigit() else pin
            chip(pdf, x, y, name, net)
            label(pdf, x + 57, y, use, 8.25, COLORS.get(net, MUTED), net is not None)
            edge, _ = xy((-1.8 if left else 23.1, 0))
            if left:
                leader = [(196, y), (205, y), (edge - 2, py), (edge + 1, py)]
            else:
                leader = [(408, y), (404, y), (edge + 3, py), (edge, py)]
            line(pdf, leader, "#aab8c5", 0.45)


def header_labels(pdf):
    placements = {
        "Power bank": (26, 120),
        "I2C": (26, 249),
        "Local switch": (26, 315),
        "Optical encoder": (26, 375),
        "Stack NeoPixels": (26, 433),
        "Ball NeoPixel": (26, 491),
        "Color sensor": (412, 264),
        "Reset switch": (412, 362),
        "3.5 mm audio jack": (412, 393),
        "Motor": (412, 447),
    }
    for title, strips in HEADERS.items():
        x, y = placements[title]
        refs = HEADER_IDS[title]
        group = refs[0] if len(refs) == 1 else f"{refs[0]}–{refs[-1]}"
        section(pdf, x, y, f"{group}  {title}")
        if title == "Reset switch":
            label(pdf, x, y + 17, "C03 EN  •  C02 GND  •  momentary N.O.", 8.8, INK)
            continue
        for i, (address, text, net) in enumerate(strips[0]):
            if text == "KEY":
                continue  # The empty key positions appear on the drawing.
            py = y + 17 + i * 11.3
            display_net = {"STACK_DIN": "STACK", "PIX_DIN": "PIX"}.get(net, net)
            loc = "I/H/G" + address[-2:] if title == "I2C" else address[2:]
            if title == "Power bank":
                loc = address.replace("-", "−")
                text = "+5 V (right)" if net == "5V" else "GND (left)"
            label(pdf, x, py, loc, 8, MUTED)
            label(pdf, x + (47 if title in ("I2C", "Power bank") else 33), py,
                  text, 9, COLORS.get(display_net, MUTED), True)


def notes(pdf, x, y, title, values, width=172, size=8.4):
    section(pdf, x, y, title, width)
    for i, message in enumerate(values):
        label(pdf, x, y + 17 + i * 12, message, size, MUTED)


def draw_page(pdf):
    pdf.setTitle("BallPoint receiver - 1:1 three-rail breadboard wiring")
    pdf.setViewerPreference("PrintScaling", "None")
    label(pdf, 26, 33, "BallPoint receiver wiring", 23, INK, True)
    label(pdf, 27, 56, 'Top view  /  USB up  /  Two 30-row breadboards  /  0.1" (2.54 mm) hole pitch', 10, MUTED)
    rect(pdf, 26, 71, 559, 19, "#edf4f9", "#d7e5ef", 3)
    label(pdf, 35, 80, "PRINT AT ACTUAL SIZE / 100%", 9, INK, True)
    label(pdf, 202, 80, "Align the ESP32’s top pins to I30 and A30. Verify the 1-inch box below.", 8.7, MUTED)

    for name, rail, color in (("5 V", "L+", COLORS["5V"]), ("3.3 V", "M+", COLORS["3V3"]),
                              ("3.3 V", "R+", COLORS["3V3"])):
        label(pdf, xy((RAILS[rail] - 0.5, 0))[0], 94, name, 7.35, color, True, "center")

    draw_stock(pdf)
    draw_module(pdf, "T", "I", "A", 30, ESP_LEFT, ESP_RIGHT, "ESP32")
    draw_module(pdf, "B", "G", "B", DF_FIRST_ROW, DF_LEFT, DF_RIGHT, "DFPlayer")
    draw_module(pdf, "B", "H", "D", DRV_FIRST_ROW, DRV_LEFT, DRV_RIGHT, "HW-627")
    draw_headers(pdf)
    for net, start, end, bends in WIRES:
        draw_wire(pdf, net, start, end, bends)
    for i, (value, start, end, _, _, optional) in enumerate(RESISTORS, 1):
        axial(pdf, i, value, start, end, optional)
    draw_stack_diode(pdf)
    x1, cy = xy(point(CAPACITOR[0]))
    x2, _ = xy(point(CAPACITOR[1]))
    line(pdf, [(x1, cy), (x2, cy)], "#84612e", 0.95)
    circle(pdf, (x1 + x2) / 2, cy, 3.5, "#fff2d7", "#84612e")
    label(pdf, (x1 + x2) / 2, cy, "+", 5.8, "#84612e", True, "center")
    label(pdf, x1 + 2.1, cy + 6.6, "C1", 5.8, "#84612e", True)

    draw_header_refs(pdf)
    gpio_labels(pdf)
    header_labels(pdf)
    label(pdf, 211, 112, "T", 8.2, INK, True, "right")
    label(pdf, 211, 346, "B", 8.2, INK, True, "right")

    notes(pdf, 412, 488, "DFPlayer Mini (optional)", [
        "B:G18–G11 and B:B18–B11. SD slot down.",
        "G18 VCC 5 V  •  G12 GND",
        "G17 RX ← GPIO32 through 1 kΩ",
        "G16 TX → GPIO33 directly",
        "G15 DAC_R  •  G14 DAC_L",
        "Line-out harness goes to a stereo AUX input.",
    ])
    notes(pdf, 26, 549, "HW-627  /  inputs left", [
        "B:H07–H02 and B:D07–D02 (0.6 in spacing).",
        "H05 GND  •  H04 VCC 5 V  •  H03 IN2 GND",
        "H02 IN1 GPIO25  •  D06 OUT1  •  D05 OUT2",
    ], size=8.2)

    rect(pdf, 415, 580, 4.2, 4.2, INK)
    label(pdf, 423, 582, "Pin 1", 7.5, MUTED)
    circle(pdf, 459, 582, 1.65, "#ffffff", "#5e7c87")
    label(pdf, 465, 582, "Key hole", 7.5, MUTED)
    circle(pdf, 511, 582, 1.65, "#ffffff", "#b35e3b")
    label(pdf, 517, 582, "Wire end", 7.5, MUTED)

    line(pdf, [(26, 605), (585, 605)], "#bfcdd7", 0.8)
    notes(pdf, 26, 620, "Assembly and power", [
        "Fit flat jumpers before seating modules.",
        "Bridge like rails across the seam.",
        "Bottom links tie GND and both 3.3 V rails.",
        "Meter 5 V and 3.3 V for isolation.",
        "Unplug the bank and lift the top 5 V link",
        "before plugging in the ESP32 USB cable.",
        "Align each grid separately if the seam differs.",
    ])
    notes(pdf, 220, 620, "Passives and harnesses", [
        "D1 replaces the B:L+05 to B:J26 jumper.",
        "D1 stripe toward B:J26 and J8 (stack).",
        "330 Ω in series with each NeoPixel DIN.",
        "R5/R6: 4.7 kΩ if I2C lacks pull-ups.",
        "R7: 47 kΩ if HW-627 EEP stays low.",
        "C1: 100 µF, 10 V or higher, + to 5 V.",
        "I2C: J2 score, J3 speed/team, J4 spare.",
        "Sensor: verify both 3.3 V feeds. INT open.",
        "This audio wiring leaves both SPK pins open.",
    ])
    section(pdf, 412, 620, "Print scale check")
    rect(pdf, 459, 636, 72, 72, "#ffffff", INK)
    label(pdf, 495, 667, "1 inch", 9.6, INK, True, "center")
    label(pdf, 495, 682, "25.4 mm", 8.7, MUTED, align="center")
    label(pdf, 412, 725, "Measure both sides of this box.", 8.4, MUTED)

    line(pdf, [(26, 744), (585, 744)], "#dce5ec", 0.7)
    label(pdf, 26, 759, "T = upper board. B:I30 = lower board, column I, row 30. Crossings have no junction.", 8.5, MUTED)
    label(pdf, 26, 772, "Grid and pin spacing are 1:1. Rail offsets and the seam are estimated from the breadboard photo.", 7.8, MUTED)
    pdf.showPage()


if __name__ == "__main__":
    validate()
    pdfmetrics.registerFont(TTFont("WiringRegular", "C:/Windows/Fonts/arial.ttf"))
    pdfmetrics.registerFont(TTFont("WiringBold", "C:/Windows/Fonts/arialbd.ttf"))
    canvas = Canvas(str(OUTPUT), pagesize=letter, pageCompression=1)
    draw_page(canvas)
    canvas.save()
    print(OUTPUT)
