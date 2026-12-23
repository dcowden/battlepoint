"""BallPoint wiring on the paired 30-row breadboards from the bench photo."""

from collections import defaultdict
from csv import writer
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.patches import Circle, FancyBboxPatch, Rectangle


ROOT = Path(__file__).resolve().parent
ROWS = range(30, 0, -1)
COLS = dict(zip("JIHGFEDCBA", (0, 1, 2, 3, 4, 7, 8, 9, 10, 11), strict=True))
BANKS = {"L": 3, "R": 22}
RAILS = {
    "L-": (0, "GND"), "L+": (1, "3.3V"),
    "M-": (16, "GND"), "M+": (17, "5V"),
    "S-": (19, "GND"), "S+": (20, "3.3V"),
    "R-": (35, "GND"), "R+": (36, "3.3V"),
}
RAIL_ROWS = tuple(y for y in range(1, 30) if y % 6)

ESP_USB_LEFT = "CLK SD0 SD1 15 2 0 4 16 17 5 18 19 GND 21 RX TX 22 23 GND".split()
ESP_USB_RIGHT = "5V CMD SD3 SD2 13 GND 12 14 27 26 25 33 32 35 34 VN VP EN 3V3".split()
ESP_NETS = {
    "3V3": "3.3V", "GND": "GND", "34": "POT", "35": "ENC_RX",
    "25": "PWM", "26": "TCS_LED", "27": "SW", "23": "PIXEL_GPIO",
    "22": "SCL", "21": "SDA",
}
DRV_OUTPUTS = "EEP OUT1 OUT2 OUT3 OUT4 ULT".split()
DRV_INPUTS = "IN4 IN3 GND VCC IN2 IN1".split()
DRV_NETS = {"OUT1": "MOTOR_1", "OUT2": "MOTOR_2", "GND": "GND",
            "IN2": "GND", "VCC": "5V", "IN1": "PWM"}


def header(column, top_row, labels, nets):
    return [(f"{column}{top_row - i:02d}", pin, nets.get(pin)) for i, pin in enumerate(labels)]


MODULES = {
    "ESP32 L": header("L:J", 30, ESP_USB_LEFT, ESP_NETS),
    "ESP32 R": header("L:B", 30, ESP_USB_RIGHT, ESP_NETS),
    "HW-627 L": header("L:G", 7, DRV_OUTPUTS, DRV_NETS),
    "HW-627 R": header("L:C", 7, DRV_INPUTS, DRV_NETS),
}
CONNECTORS = {
    "TCS34725": header("R:A", 21, "LED INT SDA SCL 3V3 GND VIN".split(),
                       {"LED": "TCS_LED", "SDA": "SDA", "SCL": "SCL", "GND": "GND", "VIN": "3.3V"}),
    "NeoPixel": header("R:A", 13, "5V DIN GND".split(), {"5V": "5V", "DIN": "PIXEL_DIN", "GND": "GND"}),
    "Motor": header("R:A", 6, ("OUT1", "OUT2"), DRV_NETS),
    "Switch": header("R:J", 22, ("SW", "GND"), {"SW": "SW", "GND": "GND"}),
    "Speed pot": header("R:J", 17, ("3V3", "WIPER", "GND"), {"3V3": "3.3V", "WIPER": "POT", "GND": "GND"}),
    "Opto": header("R:H", 10, ("TX", "RX", "GND"), {"TX": "ENC_TX", "RX": "ENC_RX", "GND": "GND"}),
    "Motor USB-C": [("M+25", "V", "5V"), ("M-25", "G", "GND")],
}
PARTS = {
    "R1 470 ohm": [("S+17", "1", "3.3V"), ("R:I10", "2", "ENC_TX")],
    "R2 10k": [("S+18", "1", "3.3V"), ("R:I09", "2", "ENC_RX")],
    "R3 330 ohm": [("R:E14", "1", "PIXEL_GPIO"), ("R:B12", "2", "PIXEL_DIN")],
    "C2 100 uF": [("L:A04", "+", "5V"), ("L:B05", "-", "GND")],
}
LINKS = [
    ("GND", "L-19", "M-19", "Outer-left ground"),
    ("GND", "M-24", "S-24", "Motor supply ground to logic ground"),
    ("GND", "S-01", "R-01", "Outer-right ground"),
    ("3.3V", "L+25", "S+25", "Outer-left 3.3 V"),
    ("3.3V", "S+02", "R+02", "Outer-right 3.3 V"),
    ("GND", "L:A25", "M-05", "ESP32 ground"),
    ("3.3V", "L:A12", "S+16", "ESP32 3V3 to logic rail"),
    ("GND", "L:A05", "M-21", "HW-627 ground"),
    ("5V", "L:B04", "M+22", "HW-627 VCC"),
    ("GND", "L:A03", "M-23", "HW-627 IN2"),
    ("5V", "M+15", "R:E13", "NeoPixel supply"),
    ("GND", "R-12", "R:B16", "TCS34725 ground"),
    ("3.3V", "R+13", "R:B15", "TCS34725 VIN"),
    ("GND", "R-16", "R:B11", "NeoPixel ground"),
    ("3.3V", "S+11", "R:I17", "Pot high lug"),
    ("GND", "S-13", "R:I15", "Pot ground"),
    ("GND", "S-06", "R:I21", "Local switch ground"),
    ("GND", "S-19", "R:I08", "Optointerrupter common"),
    ("SW", "L:A22", "R:I22", "GPIO27 to local switch"),
    ("TCS_LED", "L:A21", "R:E21", "GPIO26 to sensor LED"),
    ("SDA", "L:I17", "R:E19", "GPIO21 to sensor SDA"),
    ("SCL", "L:I14", "R:E18", "GPIO22 to sensor SCL"),
    ("PIXEL_GPIO", "L:I13", "R:D14", "GPIO23 to NeoPixel resistor"),
    ("POT", "L:A16", "R:I16", "GPIO34 to pot wiper"),
    ("ENC_RX", "L:A17", "R:G09", "GPIO35 to optical receiver"),
    ("PWM", "L:A20", "L:A02", "GPIO25 to HW-627 IN1"),
    ("MOTOR_1", "L:H06", "R:E06", "Driver OUT1 to motor lead 1"),
    ("MOTOR_2", "L:H05", "R:E05", "Driver OUT2 to motor lead 2"),
]
INK = "#183045"
COLORS = {
    "GND": "#257051", "3.3V": "#116eaa", "5V": "#c44232", "PWM": "#ad4e02",
    "MOTOR_1": "#811d2d", "MOTOR_2": "#573b46", "ENC_RX": "#a33580",
    "PIXEL_GPIO": "#6d43ae", "POT": "#267f88", "SW": "#2c53a8",
    "TCS_LED": "#85701b", "SDA": "#025e74", "SCL": "#794913",
}


def point(hole):
    prefix, ordinal = hole[:-2], int(hole[-2:])
    if prefix in RAILS:
        return RAILS[prefix][0], RAIL_ROWS[ordinal - 1]
    side, col = prefix.split(":")
    return BANKS[side] + COLS[col], 30 - ordinal


def check_layout(modules, connectors, parts, links, banks, rails, esp_grounds):
    rail_holes = [f"{rail}{n:02d}" for rail in rails for n in range(1, 26)]
    row_holes = [f"{bank}:{col}{n:02d}" for bank in banks for col in COLS for n in ROWS]
    parents = {hole: hole for hole in rail_holes + row_holes}

    def root(hole):
        while parents[hole] != hole:
            hole = parents[hole]
        return hole

    def join(a, b):
        parents[root(a)] = root(b)

    used = {}
    for ref, terminals in (modules | connectors | parts).items():
        for hole, pin, net in terminals:
            assert hole in parents and hole not in used, (ref, pin, hole)
            used[hole] = net or f"NC {ref} {pin}"
    for net, a, b, _ in links:
        for hole in (a, b):
            assert hole in parents and hole not in used, (net, hole)
            used[hole] = net
    for bank in banks:
        for n in ROWS:
            for group in ("JIHGF", "EDCBA"):
                holes = [f"{bank}:{col}{n:02d}" for col in group]
                for hole in holes[1:]:
                    join(holes[0], hole)
    for rail, (_, net) in rails.items():
        for n in range(1, 26):
            hole = f"{rail}{n:02d}"
            assert used.get(hole, net) == net, hole
            used[hole] = net
            join(f"{rail}01", hole)
    # These pins are joined inside the development board.
    for ground in esp_grounds[1:]:
        join(esp_grounds[0], ground)
    for _, a, b, _ in links:
        assert root(a) != root(b), (a, b, "redundant wire")
        join(a, b)
    islands, nets = defaultdict(set), defaultdict(set)
    for hole, net in used.items():
        islands[root(hole)].add(net)
        nets[net].add(root(hole))
    assert all(len(values) == 1 for values in islands.values()), islands
    assert all(len(values) == 1 for values in nets.values()), nets
    print(f"{len(links)} jumpers, {len(parts)} local parts, separate USB positive supplies, no opens or shorts")


def check_connections():
    check_layout(MODULES, CONNECTORS, PARTS, LINKS, BANKS, RAILS, ("L:J12", "L:J18", "L:B25"))


def txt(ax, x, y, value, **style):
    default = {"ha": "center", "va": "center", "color": INK, "fontsize": 7, "zorder": 12}
    ax.text(x, y, value, **(default | style))


def box(ax, x, y, w, h, fill, edge="#8ba0ad", z=2):
    ax.add_patch(Rectangle((x, y), w, h, facecolor=fill, edgecolor=edge, linewidth=0.9, zorder=z))


def draw_stock(ax):
    ax.set_aspect("equal")
    ax.set(xlim=(-2.2, 38.2), ylim=(32.2, -3.6))
    ax.axis("off")
    for low, high in [(-0.75, 17.65), (18.35, 36.75)]:
        ax.add_patch(FancyBboxPatch((low, -0.58), high - low, 30.15,
                                   boxstyle="round,pad=0.05,rounding_size=0.4",
                                   facecolor="#f4f7f8", edgecolor="#9fb0bd",
                                   linewidth=0.85, zorder=0))
    for rail, (x, net) in RAILS.items():
        color = COLORS[net]
        ax.plot([x, x], [0.65, 29.36], color=color, alpha=0.24, linewidth=6,
                solid_capstyle="round", zorder=1)
        for y in RAIL_ROWS:
            ax.add_patch(Circle((x, y), 0.115, edgecolor=color, facecolor="white",
                                linewidth=0.5, zorder=2))
        if rail.endswith("-"):
            for index in range(0, 25, 5):
                txt(ax, x - 0.59, RAIL_ROWS[index], f"{index + 1:02d}", fontsize=4.5, color="#506a78")
        txt(ax, x, 30.15, rail, color=color, fontsize=7.3, weight="bold")
        txt(ax, x - 0.22, 31.05, net, color=color, fontsize=6.0, rotation=45)
    for bank, start in BANKS.items():
        for y in range(30):
            for start_col in (0, 7):
                ax.plot([start + start_col - 0.32, start + start_col + 4.32], [y, y],
                        color="#c1cfda", alpha=0.55, linewidth=1.1, zorder=1)
            txt(ax, start - 0.77, y, f"{30 - y:02d}", fontsize=5.3)
            for x in COLS.values():
                box(ax, start + x - 0.105, y - 0.105, 0.21, 0.21, "white", "#9aabb8", z=2)
        for col, x in COLS.items():
            txt(ax, start + x, -0.98, col, fontsize=6.0)
        txt(ax, start + 5.5, -2.9, f"{'LEFT' if bank == 'L' else 'RIGHT'} BOARD",
            fontsize=9, weight="bold")


def draw_parts(ax, details=True):
    box(ax, 2.51, -1.93, 11.03, 20.27, "#dee8f3", "#748ca2", z=3)
    box(ax, 6.44, -2.35, 3.10, 1.56, "#adbfcc", "#748ca2", z=4)
    txt(ax, 8.0, -0.53, "USB UP", fontsize=7.4, weight="bold")
    txt(ax, 8.0, 4.0, "ESP32", fontsize=13, weight="bold")
    box(ax, 4.8, 15.7, 6.40, 2.62, "#c5d4df", "#748ca2", z=4)
    txt(ax, 8.0, 17.22, "ANTENNA", fontsize=6.5)
    box(ax, 5.55, 22.55, 6.90, 5.90, "#e3eaf2", "#748ca2", z=3)
    txt(ax, 9.0, 22.02, "HW-627", fontsize=9, weight="bold")
    txt(ax, 9.0, 23.25, "LED END", fontsize=5.7)
    connector_labels = {
        "TCS34725": (30.65, 8.10), "NeoPixel": (30.63, 16.05), "Motor": (30.65, 23.37),
        "Speed pot": (24.4, 12.13), "Switch": (24.25, 7.11), "Opto": (24.1, 19.02),
    }
    for name, terminals in CONNECTORS.items():
        if name == "Motor USB-C":
            continue
        first, last = point(terminals[0][0]), point(terminals[-1][0])
        box(ax, first[0] - 0.40, first[1] - 0.41, 0.8, last[1] - first[1] + 0.82,
            "#cfebdf", "#538b78", z=4)
        txt(ax, *connector_labels[name], name, weight="bold")
    for name, terminals in PARTS.items():
        a, b = (point(pin[0]) for pin in terminals)
        if name.startswith("C2"):
            center = ((a[0] + b[0]) / 2 + 0.36, (a[1] + b[1]) / 2)
            ax.add_patch(Circle(center, 1.18, edgecolor="#996728", facecolor="#f9e6c4",
                                linewidth=1.0, zorder=5))
            txt(ax, 13.8, 24.09, "C2", color="#835a29")
            txt(ax, a[0] + 0.28, a[1] + 0.48, "+", color="#835a29")
        else:
            ax.plot([a[0], b[0]], [a[1], b[1]], color="#a67541", linewidth=2.2,
                    solid_capstyle="round", zorder=5)
            mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
            txt(ax, mx + 0.14, my - 0.42, name.split()[0], color="#835a29", fontsize=6.3)
    for ref, terminals in (MODULES | CONNECTORS | PARTS).items():
        for index, (hole, pin, net) in enumerate(terminals):
            x, y = point(hole)
            mark = COLORS.get(net, "#3c6087") if net else "#8999a6"
            if ref in CONNECTORS and index == 0:
                box(ax, x - 0.20, y - 0.20, 0.40, 0.40, mark, mark, z=8)
            else:
                ax.add_patch(Circle((x, y), 0.19, facecolor=mark, edgecolor="#f9fafb",
                                    linewidth=0.35, zorder=8))
            if details and ref in MODULES:
                offset = 0.38 if ref.endswith(" L") else -0.43
                txt(ax, x + offset, y, pin, fontsize=5.6,
                    ha="left" if offset > 0 else "right")
            if details and ref in connector_labels:
                offset = -0.57 if x > 30 else 0.50
                name = pin if net else f"{pin} NC"
                txt(ax, x + offset, y, name, fontsize=5.65,
                    ha="right" if offset < 0 else "left")


def wire_path(number, a, b):
    route = {
        1: [(2.0, 21.55), (14.65, 21.55)],
        4: [(2.02, 29.92), (18.94, 29.92)],
        21: [(5.4, 13), (6.8, 9.9), (14.50, 9.9), (22.45, 11)],
        22: [(5.0, 16), (7.05, 10.6), (14.55, 10.6), (22.65, 12)],
        23: [(5.25, 17), (7.65, 11.3), (14.55, 11.3), (24.75, 15.3)],
        25: [(15, 13), (19, 15.0), (22.6, 18.8)],
        26: [(14.82, 10.65), (14.82, 27.4)],
        27: [(6.0, 24.08), (8.8, 23.63), (27.85, 23.63)],
        28: [(6.4, 25.15), (8.8, 24.48), (27.83, 24.48)],
    }
    return [a, *route.get(number, []), b]


def draw_wires(ax, start, stop):
    labels = []
    for number in range(start, stop + 1):
        net, start_hole, end_hole, _ = LINKS[number - 1]
        a, b = point(start_hole), point(end_hole)
        path = wire_path(number, a, b)
        xx, yy = zip(*path, strict=True)
        color = COLORS[net]
        ax.plot(xx, yy, solid_capstyle="round", solid_joinstyle="round", color="white",
                linewidth=3.4, zorder=9)
        ax.plot(xx, yy, solid_capstyle="round", solid_joinstyle="round", color=color,
                linewidth=1.85, zorder=9)
        for x, y in (a, b):
            ax.add_patch(Circle((x, y), 0.25, facecolor="white", edgecolor=color,
                                linewidth=1.15, zorder=11))
        # Keep the tags close to their wire and offset pairs that follow the same route.
        i = (len(path) - 1) // 2
        (x1, y1), (x2, y2) = path[i:i + 2]
        fraction = {9: 0.62, 10: 0.69, 21: 0.32, 22: 0.52, 23: 0.76,
                    24: 0.55, 27: 0.44, 28: 0.63}.get(number, 0.5)
        offset = {2: 0.5, 8: -0.45, 10: 0.51, 16: 0.44, 19: -0.52, 20: 0.53,
                  21: -0.38, 22: 0.31, 23: 0.45, 24: -0.40, 27: -0.34, 28: 0.34}.get(number, -0.42)
        labels.append((x1 + (x2 - x1) * fraction, y1 + (y2 - y1) * fraction + offset,
                       f"W{number:02d}", color))
    for x, y, name, color in labels:
        txt(ax, x, y, name, color=color, fontsize=6.1, weight="bold",
            bbox={"boxstyle": "round,pad=0.15", "facecolor": "white",
                  "edgecolor": color, "linewidth": 0.45})
    if start == 1:
        for x, net in ((16, "GND"), (17, "5V")):
            ax.plot([x, x, x - 2.2], [29, 29.72, 31.30],
                    color=COLORS[net], linewidth=1.7, zorder=10)
            ax.add_patch(Circle((x, 29), 0.24, edgecolor=COLORS[net], facecolor="white",
                                linewidth=1.1, zorder=11))
        txt(ax, 10.6, 31.25, "USB-C bank V / G", fontsize=6.6, weight="bold")


def page(title, subtitle):
    fig = plt.figure(figsize=(11, 8.5), facecolor="white")
    fig.text(0.073, 0.925, title, fontsize=24, weight="bold", color=INK)
    fig.text(0.074, 0.877, subtitle, fontsize=10, color="#41596d")
    return fig


def board_page(title, subtitle, group=None):
    fig = page(title, subtitle)
    ax = fig.add_axes([0.072, 0.14, 0.85, 0.71])
    draw_stock(ax)
    draw_parts(ax, details=group is None)
    if group:
        draw_wires(ax, *group)
        footer = "Rings mark wire ends. Crossings are insulated wires. Follow the numbered checklist for exact holes."
    else:
        footer = "Rows 30 to 01 run top to bottom as in the photo. Rail holes count separately from 01 to 25."
    fig.text(0.074, 0.068, footer, fontsize=9, color=INK)
    return fig


def checklist():
    fig = page("Jumper checklist", "Lettered holes use the printed breadboard row numbers. Count each rail from the top.")
    for start, x0 in [(1, 0.074), (15, 0.528)]:
        positions = (x0, x0 + 0.053, x0 + 0.118, x0 + 0.177)
        for x, name in zip(positions, ("WIRE", "FROM", "TO", "FUNCTION"), strict=True):
            fig.text(x, 0.81, name, fontsize=8, weight="bold", color=INK)
        for i, (_, a, b, purpose) in enumerate(LINKS[start - 1:start + 13]):
            y = 0.769 - i * 0.045
            if i % 2 == 0:
                fig.add_artist(Rectangle((x0 - 0.007, y - 0.014), 0.415, 0.036,
                                         facecolor="#ecf2f5", edgecolor="none"))
            for x, value in zip(positions, (f"W{i + start:02d}", a, b, purpose), strict=True):
                fig.text(x, y, value, fontsize=7.5, color=INK)
    fig.text(0.074, 0.107, "Motor USB-C  V → M+25   G → M-25", fontsize=10, color=INK, weight="bold")
    fig.text(0.51, 0.107, "ESP32  Power through its own USB jack", fontsize=10, color=INK, weight="bold")
    return fig


if __name__ == "__main__":
    check_connections()
    with (ROOT / "jumpers.csv").open("w", newline="", encoding="utf-8") as stream:
        output = writer(stream)
        output.writerow(("Wire", "Net", "From", "To", "Function"))
        output.writerows((f"W{i:02d}", *link) for i, link in enumerate(LINKS, 1))
    fig = board_page("BallPoint breadboard", "Top view from your photo, with the ESP32 USB jack at the top.")
    fig.savefig(ROOT / "BallPoint_Breadboard.png", dpi=145)
    with PdfPages(ROOT / "BallPoint_Breadboard.pdf", metadata={"Title": "BallPoint paired breadboards"}) as pdf:
        for sheet in [
            fig,
            board_page("Rails and driver power", "The center-left pair is motor 5 V. The other three positive rails carry 3.3 V.", (1, 10)),
            board_page("Connector power and ground", "The four discrete parts sit beside their loads. Values and holes are in the build notes.", (11, 18)),
            board_page("Signal and motor wires", "Keep the optical feedback wire apart from the motor pair and PWM lead.", (19, 28)),
            checklist(),
        ]:
            pdf.savefig(sheet)
            plt.close(sheet)
