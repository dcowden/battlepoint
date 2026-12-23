"""Draw and electrically check the BallPoint layout for the pictured 5-hole stripboard."""

from collections import defaultdict
from csv import writer
from math import dist, hypot
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.patches import Circle, Rectangle


ROOT = Path(__file__).resolve().parent
COLUMNS, ROWS = 25, 28
PITCH = 2.54
RAILS = {0: "GND", 6: "+3V3", 12: "+5V", 18: "GND", 24: "+3V3"}
CUTS = [((21, 17), (22, 17))]

ESP_LEFT = "3V3 EN VP VN IO34 IO35 IO32 IO33 IO25 IO26 IO27 IO14 IO12 GND IO13 SD2 SD3 CMD 5V"
ESP_RIGHT = "GND IO23 IO22 TX0 RX0 IO21 GND IO19 IO18 IO5 IO17 IO16 IO4 IO0 IO2 IO15 SD1 SD0 CLK"
ESP_NETS = {
    "3V3": "+3V3", "5V": "ESP_5V", "GND": "GND", "IO34": "POT",
    "IO35": "ENC_RX", "IO25": "MOTOR_PWM", "IO26": "SENSOR_LED",
    "IO27": "SWITCH", "IO23": "PIXEL_3V3", "IO22": "SCL", "IO21": "SDA",
}


def row(x, y, labels, mapping, step=1):
    return [(str(i + 1), (x, y + i * step), mapping.get(label), label)
            for i, label in enumerate(labels.split())]


def pins(*entries):
    return [(str(i + 1), hole, net, label) for i, (hole, net, label) in enumerate(entries)]


PARTS = {
    "J1": row(1, 0, ESP_LEFT, ESP_NETS),
    "J2": row(11, 0, ESP_RIGHT, ESP_NETS),
    "J3": row(15, 12, "IN1 IN2 VCC GND IN3 IN4",
              {"IN1": "MOTOR_PWM", "IN2": "GND", "VCC": "+5V", "GND": "GND"}),
    "J4": row(21, 12, "ULT OUT4 OUT3 OUT2 OUT1 EEP",
              {"OUT1": "MOTOR_A", "OUT2": "MOTOR_B"}),
    "J5": row(23, 19, "IR_TX IR_RX GND OUT1 OUT2",
              {"IR_TX": "ENC_TX", "IR_RX": "ENC_RX", "GND": "GND",
               "OUT1": "MOTOR_A", "OUT2": "MOTOR_B"}, step=-1),
    "J6": pins(((1, 21), "SWITCH", "SW"), ((0, 21), "GND", "GND")),
    "J7": pins(((17, 9), "PIXEL_DIN", "DIN"), ((18, 9), "GND", "GND"),
               ((19, 9), "+5V", "5V")),
    "J8": row(23, 7, "LED INT SDA SCL 3V3 GND VIN",
              {"LED": "SENSOR_LED", "SDA": "SDA", "SCL": "SCL",
               "GND": "GND", "VIN": "+3V3"}, step=-1),
    "J9": pins(((5, 25), "GND", "GND"), ((6, 25), "+3V3", "3V3"),
               ((7, 25), "POT", "WIPER")),
    "J10": pins(((16, 14), "+5V", "V"), ((18, 14), "GND", "G")),
    "D1": pins(((9, 20), "ESP_5V", "K"), ((14, 20), "+5V", "A")),
    "R1": pins(((24, 23), "+3V3", "1"), ((19, 19), "ENC_TX", "2")),
    "R2": pins(((6, 8), "+3V3", "1"), ((4, 5), "ENC_RX", "2")),
    "R3": pins(((15, 6), "PIXEL_3V3", "1"), ((15, 9), "PIXEL_DIN", "2")),
    "C2": pins(((16, 20), "+5V", "+"), ((18, 20), "GND", "-")),
}

# Adjacent copper sections are separated on the stock. All links below are insulated.
# J10's pigtails are represented by its two landing holes.
LINKS = [
    ("+3V3", (4, 0), (6, 0), "ESP32 to 3.3 V rail"),
    ("+3V3", (6, 24), (24, 24), "Join 3.3 V rails"),
    ("+3V3", (22, 1), (24, 1), "Sensor VIN"),
    ("GND", (10, 0), (18, 0), "ESP32 J2 pin 1"),
    ("GND", (10, 6), (18, 6), "ESP32 J2 pin 7"),
    ("GND", (4, 13), (0, 13), "ESP32 J1 pin 14"),
    ("GND", (0, 20), (18, 21), "Join ground rails"),
    ("GND", (22, 2), (18, 2), "Sensor ground"),
    ("GND", (4, 25), (0, 25), "Pot ground"),
    ("GND", (22, 17), (18, 17), "Motor harness ground"),
    ("GND", (17, 13), (18, 13), "HW-627 IN2"),
    ("GND", (17, 15), (18, 15), "HW-627 ground"),
    ("+5V", (12, 14), (14, 14), "HW-627 VCC"),
    ("+5V", (12, 11), (20, 9), "NeoPixel power"),
    ("+5V", (12, 20), (13, 20), "Bulk capacitor and diode anode"),
    ("ESP_5V", (4, 18), (8, 20), "Diode cathode to ESP32"),
    ("POT", (4, 4), (8, 25), "GPIO34 to pot wiper"),
    ("SWITCH", (4, 10), (2, 21), "GPIO27 to local switch"),
    ("ENC_RX", (5, 5), (20, 18), "GPIO35 to optical receiver"),
    ("MOTOR_PWM", (5, 8), (14, 12), "GPIO25 to HW-627 IN1"),
    ("SENSOR_LED", (5, 9), (22, 7), "GPIO26 to sensor LED"),
    ("SDA", (10, 5), (22, 5), "GPIO21 to sensor SDA"),
    ("SCL", (10, 2), (22, 4), "GPIO22 to sensor SCL"),
    ("PIXEL_3V3", (10, 1), (16, 6), "GPIO23 to 330 ohm resistor"),
]

COLORS = {"GND": "#657487", "+3V3": "#087f6e", "+5V": "#bf491c", "ESP_5V": "#bf491c"}
POWER_NETS = frozenset(COLORS)
SIGNAL_COLORS = {
    "POT": "#7a3fb0", "SWITCH": "#3766b8", "ENC_RX": "#963873",
    "MOTOR_PWM": "#b55207", "SENSOR_LED": "#086c9a", "SDA": "#00776b",
    "SCL": "#8e6704", "PIXEL_3V3": "#394baf", "PIXEL_DIN": "#394baf",
}
INK = "#142b40"


def column_name(x):
    group, index = divmod(x, 26)
    prefix = chr(64 + group) if group else ""
    return prefix + chr(65 + index)


def hole_name(hole):
    x, y = hole
    return f"{column_name(x)}{y + 1:02d}"


def terminal_color(net):
    if net is None:
        return "#7e8a94"
    return COLORS.get(net, "#245bb5")


def stock_edges():
    cuts = {frozenset(cut) for cut in CUTS}
    for y in range(ROWS):
        for x in range(COLUMNS - 1):
            edge = (x, y), (x + 1, y)
            if x not in RAILS and x + 1 not in RAILS and frozenset(edge) not in cuts:
                yield edge
    for x in RAILS:
        for y in range(ROWS - 1):
            yield (x, y), (x, y + 1)


def check_layout(parts, links, columns, rows, copper, cut_count, rail_nets=(), cut_holes=()):
    holes = {(x, y) for x in range(columns) for y in range(rows)} - set(cut_holes)
    roots = {hole: hole for hole in holes}

    def root(hole):
        while roots[hole] != hole:
            hole = roots[hole]
        return hole

    claims = {}
    used = set()
    for ref, part in parts.items():
        for pin, hole, net, _ in part:
            assert hole in holes and hole not in used, (ref, pin, hole)
            used.add(hole)
            claims[hole] = net or f"NC_{ref}.{pin}"
    for net, a, b, _ in links:
        for hole in (a, b):
            assert hole in holes and hole not in used, (net, hole)
            used.add(hole)
            claims[hole] = net
    for hole, net in rail_nets:
        assert claims.get(hole, net) == net, (hole, net)
        claims[hole] = net
    for a, b in copper:
        roots[root(a)] = root(b)
    islands = defaultdict(set)
    for hole, net in claims.items():
        islands[net].add(root(hole))
    minimum_links = sum(len(sections) - 1 for sections in islands.values())
    for net, a, b, _ in links:
        assert root(a) != root(b), ("redundant link", net, a, b)
        roots[root(a)] = root(b)
    copper_nets = defaultdict(set)
    net_copper = defaultdict(set)
    for hole, net in claims.items():
        copper_nets[root(hole)].add(net)
        net_copper[net].add(root(hole))
    assert all(len(nets) == 1 for nets in copper_nets.values()), copper_nets
    assert all(len(sections) == 1 for sections in net_copper.values()), net_copper
    assert minimum_links == len(links)
    print(f"{cut_count} copper cuts, {len(links)} links (minimum for this placement), "
          f"{len(used)} occupied holes, no opens or shorts")


def label(ax, x, y, value, **kwargs):
    defaults = {"fontsize": 7, "color": INK, "ha": "center", "va": "center", "zorder": 8}
    ax.text(x, y, value, **(defaults | kwargs))


def line(ax, a, b, **kwargs):
    ax.plot([a[0], b[0]], [a[1], b[1]], solid_capstyle="round", **kwargs)


def outline(ax, xy, w, h, color, *, fill="#ffffff", **kwargs):
    ax.add_patch(Rectangle(xy, w, h, facecolor=fill, edgecolor=color,
                           linewidth=1, zorder=kwargs.pop("zorder", 3), **kwargs))


def draw_stock(ax, *, flipped=False, scale=1):
    flip = lambda x: COLUMNS - 1 - x if flipped else x
    ax.set_aspect("equal")
    ax.set(xlim=(-2, COLUMNS + 1), ylim=(ROWS + 1.1, -2.4))
    ax.axis("off")
    outline(ax, (-0.5, -0.5), COLUMNS, ROWS, "#8295a6", fill="#f3f6fa", zorder=0)
    segments = list(stock_edges())
    for (x1, y1), (x2, y2) in segments:
        if x1 == x2:
            color = terminal_color(RAILS[x1])
            alpha = 0.62 if flipped else 0.34
        else:
            color, alpha = "#8195aa", 0.44 if flipped else 0.19
        line(ax, (flip(x1), y1), (flip(x2), y2), color=color,
             lw=(3.2 if x1 == x2 else 2.0) * scale, alpha=alpha, zorder=1)
    for y in range(ROWS):
        for x in range(COLUMNS):
            ax.add_patch(Circle((flip(x), y), 0.10, facecolor="#ffffff",
                                edgecolor="#899bad", linewidth=0.32, zorder=2))
        label(ax, -1.04, y, f"{y + 1:02d}", fontsize=6.3 * scale)
    for x in range(COLUMNS):
        label(ax, flip(x), -1.06, column_name(x), fontsize=6.3 * scale)
    for x, net in RAILS.items():
        label(ax, flip(x), ROWS + 0.1, net, fontsize=6.5 * scale,
              color=terminal_color(net), weight="bold")
    for (x1, y), (x2, _) in CUTS:
        x = flip((x1 + x2) / 2)
        line(ax, (x, y - 0.42), (x, y + 0.42), color="#c72836", lw=2 * scale, zorder=10)
        if flipped:
            ax.add_patch(Circle((x, y), 0.51, fill=False, edgecolor="#c72836",
                                linewidth=1, zorder=11))


def draw_components(ax, *, scale=1, details=True):
    outline(ax, (0.45, -2.12), 11.1, 3.0, "#27816f", fill="#d7efe7", zorder=3)
    label(ax, 6, -1.57, "ESP32 ANTENNA OVER EDGE", fontsize=7 * scale, weight="bold")
    outline(ax, (0.45, -0.38), 11.1, 19.15, "#8397af", fill="#e6edf5")
    label(ax, 6, 3.45, "ESP32", fontsize=11 * scale, weight="bold")
    label(ax, 6, 16.76, "Programming USB", fontsize=7 * scale)
    outline(ax, (4.66, 17.39), 2.68, 1.52, "#8296a9", fill="#cad7e4")
    outline(ax, (14.57, 11.57), 6.86, 5.86, "#8195ab", fill="#e6edf5")
    label(ax, 18.2, 11.04, "HW-627", fontsize=8 * scale, weight="bold")

    outline(ax, (21.87, 0.12), 2.44, 7.76, "#086f61", fill="#e0f0eb")
    outline(ax, (21.87, 14.12), 2.44, 5.76, "#086f61", fill="#e0f0eb")
    outline(ax, (16.13, 7.88), 3.74, 2.44, "#086f61", fill="#e0f0eb")
    outline(ax, (-0.87, 19.88), 2.74, 2.44, "#086f61", fill="#e0f0eb")
    outline(ax, (4.13, 23.88), 3.74, 2.44, "#086f61", fill="#e0f0eb")
    for x, y, value in [(21.55, 0.6, "J8 COLOR"), (24.2, 13.65, "J5 MOTOR"),
                        (18.0, 7.44, "J7 PIXEL"), (2.4, 22.63, "J6 SWITCH"),
                        (6.0, 26.7, "J9 POT")]:
        label(ax, x, y, value, fontsize=6.6 * scale, weight="bold")

    outline(ax, (13.25, 22.28), 3.5, 5.5, "#2863a1", fill="#e2edf8")
    outline(ax, (13.25, 24.43), 3.5, 3.35, "#2863a1", fill="#bad1e9")
    label(ax, 15.0, 24.10, "J10 USB-C", fontsize=6.6 * scale, weight="bold")
    for ref in ("D1", "R1", "R2", "R3"):
        a, b = (pin[1] for pin in PARTS[ref])
        line(ax, a, b, color="#8a6033", lw=2.2 * scale, zorder=4)
        x, y = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
        offsets = {"D1": (0, 0.56), "R1": (0.88, 0.18), "R2": (0.8, -0.2), "R3": (-0.66, 0)}
        dx, dy = offsets[ref]
        label(ax, x + dx, y + dy, ref, color="#7d4d22", fontsize=7 * scale)
    ax.add_patch(Circle((17, 20), 1.51, edgecolor="#8a6033", facecolor="#f6ecd7", zorder=5))
    label(ax, 17.05, 20.77, "C2", color="#7d4d22", fontsize=6.5 * scale)

    for ref, part in PARTS.items():
        for pin, (x, y), net, name in part:
            size = 0.28 if pin == "1" else 0.21
            color = terminal_color(net)
            if pin == "1":
                outline(ax, (x - size, y - size), 2 * size, 2 * size,
                        color, fill=color, zorder=7)
            else:
                ax.add_patch(Circle((x, y), size, color=color, zorder=7))
            if details and ref in ("J1", "J2", "J3", "J4"):
                offset = {"J1": 0.50, "J2": -1.33, "J3": 0.32, "J4": -0.50}[ref]
                label(ax, x + offset, y, name, fontsize=5.1 * scale,
                      ha="left" if offset > 0 else "right")
    for x, y, value in [(8.96, 20.81, "K"), (16, 19.0, "+"),
                        (16.0, 13.55, "V"), (18.0, 13.55, "G"),
                        (13.9, 22.82, "G"), (16.1, 22.82, "V")]:
        label(ax, x, y, value, fontsize=6.6 * scale, weight="bold")


def draw_links(ax, links=LINKS):
    for net, a, b, _ in links:
        color = terminal_color(net)
        for hole in (a, b):
            ax.add_patch(Circle(hole, 0.19, fill=False, edgecolor=color, linewidth=1.05, zorder=9))


def figure(title, details):
    fig = plt.figure(figsize=(8.5, 11), facecolor="white")
    fig.text(0.075, 0.95, title, fontsize=24, weight="bold", color=INK)
    fig.text(0.075, 0.912, details, fontsize=10, color="#425a70", linespacing=1.5)
    return fig


def segment_distance(point, start, end):
    dx, dy = end[0] - start[0], end[1] - start[1]
    t = ((point[0] - start[0]) * dx + (point[1] - start[1]) * dy) / (dx * dx + dy * dy)
    t = max(0, min(t, 1))
    return dist(point, (start[0] + t * dx, start[1] + t * dy))


def wire_page(links, draw_board, draw_parts, usb, *, power):
    title = "Power and ground wires" if power else "Signal wires"
    fig = figure(title, "Component-side view. Match each wire to its hole pair on the checklist.")
    ax = fig.add_axes([0.075, 0.17, 0.85, 0.70])
    draw_board(ax)
    draw_parts(ax, details=False)
    numbered = [(i, net, a, b) for i, (net, a, b, _) in enumerate(links, 1)
                if (net in POWER_NETS) == power]
    if power:
        numbered += usb
    ordered = sorted(numbered, key=lambda wire: dist(wire[2], wire[3]), reverse=True)
    chosen = []
    endpoints = {end for _, _, a, b in ordered for end in (a, b)}
    for tag, net, a, b in ordered:
        color = COLORS.get(net, SIGNAL_COLORS.get(net, "#245bb5"))
        line(ax, a, b, color="white", lw=3.7, zorder=9)
        line(ax, a, b, color=color, lw=1.9, zorder=9)
        for hole in (a, b):
            ax.add_patch(Circle(hole, 0.22, facecolor="white", edgecolor=color,
                                linewidth=1.15, zorder=10))
        dx, dy = b[0] - a[0], b[1] - a[1]
        magnitude = hypot(dx, dy)
        options = [(a[0] + dx * t + dy / magnitude * offset,
                    a[1] + dy * t - dx / magnitude * offset)
                   for t in (0.50, 0.35, 0.65, 0.24, 0.76) for offset in (0.42, -0.42, 0.73, -0.73)]
        def clearance(point):
            separation = min((dist(point, q) for q in chosen), default=3.0)
            other_wires = min((segment_distance(point, start, end)
                               for code, _, start, end in ordered if code != tag), default=3.0)
            return min(separation, 1.1 * other_wires,
                       1.5 * min(dist(point, q) for q in endpoints))

        x, y = max(options, key=clearance)
        chosen.append((x, y))
        code = f"W{tag:02d}" if isinstance(tag, int) else tag
        label(ax, x, y, code, fontsize=6.3, color=color, weight="bold", zorder=12,
              bbox={"boxstyle": "round,pad=0.15", "facecolor": "white", "edgecolor": color,
                    "linewidth": 0.5})
    fig.text(0.10, 0.11, "Rings mark wire ends. Crossings pass over each other.", fontsize=10, color=INK)
    fig.text(0.10, 0.082, "Bend insulated wires to clear sockets and keep them flat beneath modules.",
             fontsize=10, color=INK)
    return fig


def full_page(flipped=False):
    title = "Copper side" if flipped else "Component side"
    details = ("Flip left to right. Keep row 01 at the top. The ruler page is actual size."
               if flipped else "View from above. The antenna projects over the top edge.")
    fig = figure(title, details)
    ax = fig.add_axes([0.075, 0.17, 0.85, 0.70])
    draw_stock(ax, flipped=flipped)
    if flipped:
        fig.text(0.10, 0.112, "CUT   V18 / W18", fontsize=13, weight="bold", color="#c72836")
        fig.text(0.10, 0.084, "Cut between holes so W18 stays available for a jumper.", fontsize=10, color=INK)
    else:
        draw_components(ax)
        draw_links(ax)
        fig.text(0.10, 0.108, "Filled square = pin 1    |    Hollow ring = jumper end", fontsize=10, color=INK)
        fig.text(0.10, 0.080, "Use the jumper table to pair the rings. Connect the breakout at V and G.", fontsize=10, color=INK)
    return fig


def template_page():
    fig = figure("1:1 templates", "Print Actual Size (100%). Verify the 25.4 mm line with a ruler.")
    x_span, y_span = COLUMNS + 3, ROWS + 3.5
    w = x_span * PITCH / 25.4 / 8.5
    h = y_span * PITCH / 25.4 / 11
    for left, flipped in [(0.085, False), (0.54, True)]:
        fig.text(left + 0.04, 0.841, "Copper side" if flipped else "Component side",
                 fontsize=12, color=INK, weight="bold")
        ax = fig.add_axes([left, 0.825 - h, w, h])
        draw_stock(ax, flipped=flipped, scale=0.72)
        if not flipped:
            draw_components(ax, scale=0.67)
            draw_links(ax)
    x0 = 0.12
    fig.add_artist(plt.Line2D([x0, x0 + 1 / 8.5], [0.436, 0.436], color=INK, linewidth=1.1))
    fig.text(x0, 0.413, "25.4 mm", fontsize=9, color=INK)
    fig.text(0.12, 0.36, "Stock pattern", fontsize=13, weight="bold", color=INK)
    fig.text(0.12, 0.326, "Begin at an interior long rail. Keep five rails and four banks of five holes.",
             fontsize=10, color=INK)
    fig.text(0.12, 0.298, "Use 28 consecutive holes along the rails from the 0.1-inch grid.",
             fontsize=10, color=INK)
    fig.text(0.12, 0.27, "Drawings share letter/number labels. The copper-side letters read right to left.",
             fontsize=10, color=INK)
    return fig


def jumper_page(links=LINKS, usb_text="V to Q15 (+5 V)    |    G to S15 (ground)"):
    fig = figure("Jumper checklist", "Use the hole labels from the component-side drawing.")
    headings = [(0.122, "WIRE"), (0.185, "NET"), (0.30, "FROM"),
                (0.40, "TO"), (0.50, "FUNCTION")]
    for x, name in headings:
        fig.text(x, 0.857, name, fontsize=9, color=INK, weight="bold")
    for i, (net, a, b, purpose) in enumerate(links, 1):
        y = 0.828 - (i - 1) * 0.028
        if i % 2 == 0:
            fig.add_artist(Rectangle((0.075, y - 0.010), 0.85, 0.026,
                                     facecolor="#edf2f7", edgecolor="none"))
        fig.add_artist(Rectangle((0.09, y - 0.0005), 0.012, 0.0093,
                                 facecolor="white", edgecolor="#748ca4", linewidth=0.75))
        for x, value in [(0.122, f"W{i:02d}"), (0.185, net), (0.30, hole_name(a)),
                         (0.40, hole_name(b)), (0.50, purpose)]:
            fig.text(x, y, value, fontsize=9, color=INK)
    fig.text(0.08, 0.115, "USB-C pigtails", fontsize=12, weight="bold", color=INK)
    fig.text(0.08, 0.086, usb_text, fontsize=10, color=INK)
    return fig


def write_tables(root=ROOT, parts=PARTS, links=LINKS):
    with (root / "jumpers.csv").open("w", newline="", encoding="utf-8") as stream:
        output = writer(stream)
        output.writerow(("Link", "Net", "From", "To", "Function"))
        for i, (net, a, b, purpose) in enumerate(links, 1):
            output.writerow((f"W{i:02d}", net, hole_name(a), hole_name(b), purpose))
    with (root / "pins.csv").open("w", newline="", encoding="utf-8") as stream:
        output = writer(stream)
        output.writerow(("Reference", "Pin", "Hole", "Label", "Net"))
        for ref, part in parts.items():
            for pin, hole, net, label_text in part:
                output.writerow((ref, pin, hole_name(hole), label_text, net or "NC"))


if __name__ == "__main__":
    rail_nets = (((x, y), net) for x, net in RAILS.items() for y in range(ROWS))
    check_layout(PARTS, LINKS, COLUMNS, ROWS, stock_edges(), len(CUTS), rail_nets)
    write_tables()
    usb = [("V", "+5V", (16.1, 22.82), PARTS["J10"][0][1]),
           ("G", "GND", (13.9, 22.82), PARTS["J10"][1][1])]
    with PdfPages(ROOT / "BallPoint_Stripboard.pdf", metadata={"Title": "BallPoint receiver stripboard"}) as pdf:
        for page in (full_page(), wire_page(LINKS, draw_stock, draw_components, usb, power=True),
                     wire_page(LINKS, draw_stock, draw_components, usb, power=False),
                     full_page(True), template_page(), jumper_page()):
            pdf.savefig(page)
            plt.close(page)
