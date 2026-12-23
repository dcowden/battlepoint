"""BallPoint with two 30-row breadboards stacked end to end."""

import sys
from csv import writer
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent))
from draw_breadboard import (  # noqa: E402
    COLS, COLORS, DRV_INPUTS, DRV_NETS, DRV_OUTPUTS, ESP_NETS, ESP_USB_LEFT,
    ESP_USB_RIGHT, INK, RAIL_ROWS, box, check_layout, header, txt,
)

import matplotlib.pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.patches import Circle, FancyBboxPatch


BOARDS = {"T": 0, "B": 31.6}
RAILS = {
    f"{board}{rail}": (x, net)
    for board in BOARDS
    for rail, x, net in (("L-", 0, "GND"), ("L+", 1, "3.3V"), ("R-", 16, "GND"), ("R+", 17, "5V"))
}
MODULES = {
    "ESP32 L": header("T:J", 30, ESP_USB_LEFT, ESP_NETS),
    "ESP32 R": header("T:B", 30, ESP_USB_RIGHT, ESP_NETS),
    "HW-627 L": header("B:G", 7, DRV_OUTPUTS, DRV_NETS),
    "HW-627 R": header("B:C", 7, DRV_INPUTS, DRV_NETS),
}
CONNECTORS = {
    "TCS34725": header("T:J", 10, "LED INT SDA SCL 3V3 GND VIN".split(),
                       {"LED": "TCS_LED", "SDA": "SDA", "SCL": "SCL", "GND": "GND", "VIN": "3.3V"}),
    "Switch": header("T:A", 10, ("SW", "GND"), {"SW": "SW", "GND": "GND"}),
    "Speed pot": header("B:J", 30, ("3V3", "WIPER", "GND"), {"3V3": "3.3V", "WIPER": "POT", "GND": "GND"}),
    "Opto": header("B:H", 25, ("TX", "RX", "GND"), {"TX": "ENC_TX", "RX": "ENC_RX", "GND": "GND"}),
    "NeoPixel": header("B:A", 28, ("5V", "DIN", "GND"), {"5V": "5V", "DIN": "PIXEL_DIN", "GND": "GND"}),
    "Motor": header("B:J", 6, ("OUT1", "OUT2"), DRV_NETS),
    "Motor USB-C": [("BR+25", "V", "5V"), ("BR-25", "G", "GND")],
}
PARTS = {
    "R1 470 ohm": [("BL+05", "1", "3.3V"), ("B:I25", "2", "ENC_TX")],
    "R2 10k": [("BL+06", "1", "3.3V"), ("B:I24", "2", "ENC_RX")],
    "R3 330 ohm": [("B:E30", "1", "PIXEL_GPIO"), ("B:B27", "2", "PIXEL_DIN")],
    "C2 100 uF": [("B:A04", "+", "5V"), ("B:B05", "-", "GND")],
}
LINKS = [
    ("GND", "TL-25", "BL-01", "Bridge left grounds across the seam"),
    ("3.3V", "TL+25", "BL+01", "Bridge 3.3 V across the seam"),
    ("GND", "TR-25", "BR-01", "Bridge right grounds across the seam"),
    ("5V", "TR+25", "BR+01", "Bridge 5 V across the seam"),
    ("GND", "BL-19", "BR-19", "Join left and right ground pairs"),
    ("GND", "T:A25", "TR-05", "ESP32 ground to right ground"),
    ("3.3V", "T:E12", "TL+16", "ESP32 3V3 to left positive rail"),
    ("GND", "B:A05", "BR-21", "HW-627 ground"),
    ("5V", "B:B04", "BR+22", "HW-627 VCC"),
    ("GND", "B:A03", "BR-23", "HW-627 IN2"),
    ("5V", "B:B28", "BR+02", "NeoPixel 5 V"),
    ("GND", "B:B26", "BR-04", "NeoPixel ground"),
    ("GND", "T:I05", "TL-21", "Color sensor ground"),
    ("3.3V", "T:I04", "TL+22", "Color sensor VIN"),
    ("GND", "T:B09", "TR-18", "Local switch ground"),
    ("3.3V", "B:I30", "BL+02", "Pot high lug"),
    ("GND", "B:I28", "BL-03", "Pot ground"),
    ("GND", "B:I23", "BL-06", "Optointerrupter common"),
    ("SW", "T:D22", "T:D10", "GPIO27 to local switch"),
    ("TCS_LED", "T:E21", "T:G10", "GPIO26 to color sensor LED"),
    ("SDA", "T:I17", "T:F08", "GPIO21 to sensor SDA"),
    ("SCL", "T:I14", "T:G07", "GPIO22 to sensor SCL"),
    ("PIXEL_GPIO", "T:I13", "B:D30", "GPIO23 to NeoPixel resistor"),
    ("POT", "T:E16", "B:F29", "GPIO34 to pot wiper"),
    ("ENC_RX", "T:E17", "B:F24", "GPIO35 to optical receiver"),
    ("PWM", "T:A20", "B:A02", "GPIO25 to HW-627 IN1"),
]
# Interior bends keep the signal runs largely vertical and the PWM lead on the right.
BENDS = {
    7: [(9.45, 16.8), (8.55, 14.65), (4.75, 14.65), (2.45, 16.65)],
    16: [(3.50, 31.95), (2.50, 33.60)],
    17: [(2.96, 34.75), (1.34, 34.75)],
    19: [(11.60, 8.70), (11.60, 19.35)],
    20: [(9.35, 9.65), (9.35, 17.45), (8.65, 18.15)],
    21: [(4.55, 13.85), (4.55, 20.85), (5.65, 22)],
    22: [(5.25, 17.05), (5.25, 22.10)],
    23: [(6.00, 18.75), (6.00, 27.25), (7.90, 29.15), (10.65, 30.60)],
    24: [(8.15, 15.85), (8.15, 30.85)],
    25: [(9.78, 14.55), (9.78, 23.65), (7.32, 27.25), (7.32, 36.55)],
    26: [(14.86, 10.75), (14.86, 58.82)],
}
BOARD_TOPICS = {
    "All wires": (1, 26),
    "Power and grounds": (1, 18),
    "Signals under the ESP32": (19, 26),
}
def point(hole):
    prefix, ordinal = hole[:-2], int(hole[-2:])
    if prefix in RAILS:
        return RAILS[prefix][0], BOARDS[prefix[0]] + RAIL_ROWS[ordinal - 1]
    board, col = prefix.split(":")
    return 3 + COLS[col], BOARDS[board] + 30 - ordinal


def draw_stock(ax):
    ax.set_aspect("equal")
    ax.set(xlim=(-3.2, 20.4), ylim=(65.6, -4.1))
    ax.axis("off")
    for board, top in BOARDS.items():
        ax.add_patch(FancyBboxPatch((-0.72, top - 0.54), 18.44, 30.08,
                                   boxstyle="round,pad=0.03,rounding_size=0.37",
                                   facecolor="#f1f5f7", edgecolor="#9fb0bd", linewidth=0.85, zorder=0))
        for y in range(30):
            for x in (3, 10):
                ax.plot([x - 0.32, x + 4.32], [top + y, top + y], color="#c4d2db",
                        alpha=0.72, linewidth=0.8, zorder=1)
            txt(ax, 2.28, top + y, f"{30 - y:02d}", fontsize=5.2)
            for x in COLS.values():
                box(ax, 2.905 + x, top + y - 0.095, 0.19, 0.19, "white", "#9aabb8", z=2)
        for col, x in COLS.items():
            txt(ax, 3 + x, top - 0.95, col, fontsize=5.6)
        txt(ax, -1.60, top + 13.7, f"{board}  {'TOP' if board == 'T' else 'BOTTOM'}",
            fontsize=7.5, weight="bold", rotation=90)
    for rail, (x, net) in RAILS.items():
        top = BOARDS[rail[0]]
        color = COLORS[net]
        ax.plot([x, x], [top + 0.78, top + 29.22], color=color, alpha=0.23, linewidth=5.2,
                solid_capstyle="round", zorder=1)
        for y in RAIL_ROWS:
            ax.add_patch(Circle((x, top + y), 0.11, edgecolor=color, facecolor="white",
                                linewidth=0.45, zorder=2))
        txt(ax, x - 0.21, top - 1.02, rail, color=color, fontsize=5.7, rotation=60, weight="bold")
        if rail.endswith("-"):
            for index in range(0, 25, 5):
                txt(ax, x - 0.58, top + RAIL_ROWS[index], f"{index + 1:02d}", fontsize=4.75, color="#526977")


def draw_parts(ax, details=False):
    lower = BOARDS["B"]
    box(ax, 2.51, -1.93, 11.03, 20.27, "#e1eaf4", "#748ca2", z=3)
    box(ax, 6.45, -2.35, 3.10, 1.56, "#adbfcc", "#748ca2", z=4)
    txt(ax, 8.0, -0.49, "USB UP", fontsize=6.7, weight="bold")
    txt(ax, 8.0, 3.60, "ESP32", fontsize=12, weight="bold")
    box(ax, 4.80, 15.7, 6.40, 2.62, "#d2dee6", "#8aa1b5", z=4)
    if details:
        txt(ax, 8.0, 17.18, "ANTENNA", fontsize=5.4)
    box(ax, 5.55, lower + 22.55, 6.90, 5.90, "#e3eaf2", "#748ca2", z=3)
    txt(ax, 8.98, lower + 22.01, "HW-627", fontsize=8.6, weight="bold")
    txt(ax, 9.0, lower + 23.15, "LED END", fontsize=5.3)
    names = {
        "TCS34725": (5.38, 19.15), "Switch": (12.37, 19.19),
        "Speed pot": (5.15, lower + 0.52), "Opto": (6.90, lower + 4.36),
        "NeoPixel": (13.0, lower + 5.20),
    }
    for name, terminals in CONNECTORS.items():
        if name not in names:
            continue
        first, last = point(terminals[0][0]), point(terminals[-1][0])
        box(ax, first[0] - 0.40, first[1] - 0.40, 0.80, last[1] - first[1] + 0.80,
            "#d9eee3", "#538b78", z=4)
        txt(ax, *names[name], name, fontsize=6.9, weight="bold")
    for name, terminals in PARTS.items():
        a, b = (point(pin[0]) for pin in terminals)
        if name.startswith("C2"):
            center = ((a[0] + b[0]) / 2 + 0.35, (a[1] + b[1]) / 2)
            ax.add_patch(Circle(center, 1.18, edgecolor="#996728", facecolor="#f9e6c4",
                                linewidth=0.9, zorder=5))
            txt(ax, 14.05, lower + 24.06, "C2", color="#835a29", fontsize=6.1)
            txt(ax, a[0] + 0.25, a[1] + 0.50, "+", color="#835a29", fontsize=6.0)
        else:
            ax.plot([a[0], b[0]], [a[1], b[1]], color="#a67541", linewidth=2.0,
                    solid_capstyle="round", zorder=5)
            mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
            txt(ax, mx, my - 0.43, name.split()[0], color="#835a29", fontsize=6.2)
    for ref, terminals in (MODULES | CONNECTORS | PARTS).items():
        for index, (hole, pin, net) in enumerate(terminals):
            x, y = point(hole)
            mark = COLORS.get(net, "#3c6087") if net else "#8999a6"
            if ref in CONNECTORS and index == 0:
                box(ax, x - 0.20, y - 0.20, 0.40, 0.40, mark, mark, z=8)
            else:
                ax.add_patch(Circle((x, y), 0.17, facecolor=mark, edgecolor="#f9fafb",
                                    linewidth=0.30, zorder=8))
            if details and ref in MODULES:
                offset = 0.37 if ref.endswith(" L") else -0.40
                txt(ax, x + offset, y, pin, fontsize=5.1, ha="left" if offset > 0 else "right")
            if details and ref in names:
                offset = -0.57 if x > 12 else 0.52
                txt(ax, x + offset, y, pin if net else f"{pin} NC", fontsize=5.4,
                    ha="right" if offset < 0 else "left")


def wire(ax, path, color):
    xx, yy = zip(*path, strict=True)
    for shade, width in (("white", 2.7), (color, 1.39)):
        ax.plot(xx, yy, color=shade, linewidth=width, zorder=9,
                solid_capstyle="round", solid_joinstyle="round")
    for x, y in (path[0], path[-1]):
        ax.add_patch(Circle((x, y), 0.22, facecolor="white", edgecolor=color,
                            linewidth=0.85, zorder=11))


def draw_external(ax):
    lower = BOARDS["B"]
    for net, hole, bends, tail in [
        ("MOTOR_1", "B:J06", [(1.9, lower + 24), (-0.95, lower + 26)], (-0.95, 63.38)),
        ("MOTOR_2", "B:J05", [(1.84, lower + 25), (-0.38, lower + 27)], (-0.38, 63.38)),
        ("GND", "BR-25", [(16.0, lower + 29.9), (15.0, 62.9)], (15.0, 63.65)),
        ("5V", "BR+25", [(17.0, lower + 30.1), (16.03, 62.9)], (16.03, 63.65)),
    ]:
        wire(ax, [point(hole), *bends, tail], COLORS[net])
    txt(ax, 0.1, 64.52, "To motor", fontsize=6.9, weight="bold")
    txt(ax, 15.2, 64.52, "To USB-C bank", fontsize=6.9, weight="bold")
    ax.plot([7.99, 7.99], [-2.33, -3.10], color="#6e8192", linewidth=2.15, zorder=9)
    txt(ax, 10.1, -3.13, "ESP32 USB", fontsize=5.85)


def draw_links(ax, first, last):
    marks = []
    for number in range(first, last + 1):
        net, a, b, _ = LINKS[number - 1]
        color = COLORS[net]
        path = [point(a), *BENDS.get(number, ()), point(b)]
        wire(ax, path, color)
        (x1, y1), (x2, y2) = path[(len(path) - 1) // 2:][:2]
        fraction = {1: 0.4, 2: 0.67, 3: 0.4, 4: 0.67, 19: 0.52, 20: 0.48,
                    21: 0.53, 22: 0.65, 23: 0.48, 24: 0.63, 25: 0.73, 26: 0.56}.get(number, 0.5)
        offset_x, offset_y = {
            1: (-1.02, -0.16), 2: (0.9, -0.17), 3: (-0.92, -0.13), 4: (1.03, -0.10),
            6: (0.15, -0.50), 7: (-0.11, -0.45), 8: (0.0, -0.57), 9: (-0.16, -0.39),
            13: (-0.25, -0.47), 14: (-0.15, 0.53), 15: (0.07, 0.41), 16: (-0.22, -0.49),
            17: (0.31, 0.49), 18: (-0.17, -0.49), 19: (0.65, 0), 20: (0.60, 0),
            21: (-0.63, -0.08), 22: (-0.56, 0), 23: (0.62, 0), 24: (0.64, -0.06),
            25: (0.14, 0.32), 26: (0.63, 0),
        }.get(number, (0, -0.46))
        marks.append((x1 + (x2 - x1) * fraction + offset_x, y1 + (y2 - y1) * fraction + offset_y,
                      f"W{number:02d}", color))
    for x, y, name, color in marks:
        txt(ax, x, y, name, color=color, fontsize=5.35, weight="bold", zorder=13,
            bbox={"boxstyle": "round,pad=0.12", "facecolor": "white", "edgecolor": color,
                  "linewidth": 0.38})


def side_text(fig, heading, entries):
    fig.text(0.445, 0.832, heading, fontsize=15, weight="bold", color=INK)
    y = 0.79
    for title, lines in entries:
        fig.text(0.445, y, title, fontsize=10.8, weight="bold", color=INK)
        y -= 0.026
        for line_text in lines:
            fig.text(0.445, y, line_text, fontsize=9.3, color="#40586d")
            y -= 0.022
        y -= 0.030


def board_page(title, subtitle, entries, group=None):
    fig = plt.figure(figsize=(8.5, 11), facecolor="white")
    fig.text(0.071, 0.948, title, fontsize=23, weight="bold", color=INK)
    fig.text(0.071, 0.911, subtitle, fontsize=9.4, color="#40586d")
    ax = fig.add_axes([0.060, 0.064, 0.355, 0.805])
    draw_stock(ax)
    draw_parts(ax, details=group is None)
    if group:
        draw_links(ax, *group)
        if group[0] == 1:
            draw_external(ax)
    side_text(fig, "Build reference", entries)
    return fig


def checklist():
    fig = plt.figure(figsize=(8.5, 11), facecolor="white")
    fig.text(0.071, 0.951, "Narrow breadboard jumper checklist", fontsize=21, weight="bold", color=INK)
    fig.text(0.072, 0.916, "T is the top board. B is the bottom board. Count rail holes from the top of each board.",
             fontsize=9.2, color="#40586d")
    columns = (0.074, 0.15, 0.282, 0.421)
    for x, name in zip(columns, ("WIRE", "FROM", "TO", "FUNCTION"), strict=True):
        fig.text(x, 0.861, name, fontsize=8, weight="bold", color=INK)
    for i, (_, a, b, purpose) in enumerate(LINKS):
        y = 0.835 - i * 0.0267
        if i % 2 == 0:
            fig.add_artist(plt.Rectangle((0.065, y - 0.009), 0.868, 0.023,
                                         facecolor="#edf2f5", edgecolor="none"))
        for x, value in zip(columns, (f"W{i + 1:02d}", a, b, purpose), strict=True):
            fig.text(x, y, value, fontsize=8.5, color=INK)
    fig.text(0.074, 0.119, "Motor leads   B:J06 (OUT1) and B:J05 (OUT2)", fontsize=9.4, weight="bold", color=INK)
    fig.text(0.074, 0.087, "5 V bank    V → BR+25, G → BR-25       ESP32    Power from its own USB jack",
             fontsize=9.1, color=INK)
    return fig


ALL_NOTES = [
    ("Top board", ("ESP32 USB faces up. The switch and TCS34725", "sit just below the ESP32.")),
    ("Bottom board", ("Pot and opto on the 3.3 V side. NeoPixel on the", "5 V side. HW-627 and motor leads at the bottom.")),
    ("Rail pairs", ("Left    3.3 V and common ground", "Right  5 V and common ground")),
    ("Every connection shown", ("W01–W26 are numbered jumpers. R1–R3 and C2", "are local parts. The motor and USB leads exit", "at the bottom. Crossings are insulated wires.")),
    ("Routing", ("Put long signal wires in the trench under the", "ESP32 before seating it. Keep the orange PWM", "run on the right, away from the encoder lead.")),
]
PLACEMENT_NOTES = [
    ("Top sockets", ("ESP32 at T:J30–J12 and T:B30–B12.", "Use the printed row numbers on each board.")),
    ("Bottom sockets", ("HW-627 at B:G07–G02 and B:C07–C02.", "The LED end points toward the ESP32.")),
    ("Connector order", ("The filled square is pin 1 of each connector.", "INT and 3V3 on the TCS34725 are isolated.")),
    ("Rail hole coordinates", ("TL+25 is hole 25 down the top board's left", "positive rail. That count restarts on board B.")),
]
POWER_NOTES = [
    ("Seam links", ("W01–W04 continue each rail to the lower board.", "W05 joins the left and right ground pairs.")),
    ("Supply entry", ("External 5 V goes to BR+25 and BR-25.", "The ESP32 uses its own USB. Its 3V3 pin", "feeds the left positive rail through W07.")),
    ("Local parts", ("R1   470 Ω optical emitter series", "R2   10 kΩ encoder pull-up", "R3   330 Ω NeoPixel data series", "C2   100 µF, ≥10 V, positive at B:A04")),
]
SIGNAL_NOTES = [
    ("Install these before the ESP32", ("GPIO21, 22 and 23 terminate on the left side.", "GPIO25, 26, 27, 34 and 35 use the right side.", "A wire can use a free hole on its own five-hole", "strip. The checklist specifies the drawn holes.")),
    ("Motor leads", ("The motor plugs into B:J06 and B:J05. These", "share the driver's OUT1 and OUT2 strips.", "The motor leads appear on the all-wires page.")),
]


if __name__ == "__main__":
    check_layout(MODULES, CONNECTORS, PARTS, LINKS, BOARDS, RAILS, ("T:J12", "T:J18", "T:B25"))
    with (ROOT / "jumpers.csv").open("w", newline="", encoding="utf-8") as stream:
        output = writer(stream)
        output.writerow(("Wire", "Net", "From", "To", "Function"))
        output.writerows((f"W{i:02d}", *link) for i, link in enumerate(LINKS, 1))

    all_wires = board_page("BallPoint narrow breadboard", "Top view. Two 30-row boards end to end.",
                           ALL_NOTES, BOARD_TOPICS["All wires"])
    all_wires.savefig(ROOT / "BallPoint_Narrow.png", dpi=160)
    with PdfPages(ROOT / "BallPoint_Narrow.pdf", metadata={"Title": "BallPoint narrow breadboard"}) as pdf:
        for page in [
            all_wires,
            board_page("Component placement", "Row 30 is at the top of each board, as in the original build.",
                       PLACEMENT_NOTES),
            board_page("Power and grounds", "3.3 V down the left. 5 V down the right. Both ground rails are common.",
                       POWER_NOTES, BOARD_TOPICS["Power and grounds"]),
            board_page("Signals under the ESP32", "The wires drawn over the module run underneath it.",
                       SIGNAL_NOTES, BOARD_TOPICS["Signals under the ESP32"]),
            checklist(),
        ]:
            pdf.savefig(page)
            plt.close(page)
