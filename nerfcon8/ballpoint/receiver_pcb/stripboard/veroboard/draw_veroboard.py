"""BallPoint layout for single-sided 0.1-inch continuous copper strips."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent))
from draw_layout import (  # noqa: E402
    ESP_LEFT, ESP_NETS, ESP_RIGHT, INK, PITCH, check_layout, column_name,
    draw_links, figure, hole_name, jumper_page, label, line, outline,
    pins, row, terminal_color, wire_page, write_tables,
)

import matplotlib.pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.patches import Circle


COLUMNS, ROWS = 28, 30
CUT_GROUPS = [
    ("ESP32 socket isolation", [(10, y) for y in range(19)]),
    ("Pot and switch branches", [(3, 5), (3, 6), (3, 11)]),
    ("NeoPixel resistor and sensor VIN", [(19, 1), (23, 1)]),
    ("Sensor socket isolation", [(21, y) for y in (2, 3, 4, 6, 7)]),
    ("HW-627 socket isolation", [(20, y) for y in range(19, 25)]),
    ("NeoPixel DIN and motor harness ground", [(8, 23), (24, 24)]),
]
CUT_HOLES = {hole for _, group in CUT_GROUPS for hole in group}

PARTS = {
    "J1": row(5, 0, ESP_LEFT, ESP_NETS),
    "J2": row(15, 0, ESP_RIGHT, ESP_NETS),
    "J3": row(17, 19, "IN1 IN2 VCC GND IN3 IN4",
              {"IN1": "MOTOR_PWM", "IN2": "GND", "VCC": "+5V", "GND": "GND"}),
    "J4": row(23, 19, "ULT OUT4 OUT3 OUT2 OUT1 EEP",
              {"OUT1": "MOTOR_A", "OUT2": "MOTOR_B"}),
    "J5": row(26, 26, "IR_TX IR_RX GND OUT1 OUT2",
              {"IR_TX": "ENC_TX", "IR_RX": "ENC_RX", "GND": "GND",
               "OUT1": "MOTOR_A", "OUT2": "MOTOR_B"}, step=-1),
    "J6": row(1, 10, "SW GND", {"SW": "SWITCH", "GND": "GND"}),
    "J7": row(1, 23, "DIN GND 5V", {"DIN": "PIXEL_DIN", "GND": "GND", "5V": "+5V"}, step=-1),
    "J8": row(26, 7, "LED INT SDA SCL 3V3 GND VIN",
              {"LED": "SENSOR_LED", "SDA": "SDA", "SCL": "SCL",
               "GND": "GND", "VIN": "+3V3"}, step=-1),
    "J9": row(1, 6, "GND 3V3 WIPER", {"GND": "GND", "3V3": "+3V3", "WIPER": "POT"}, step=-1),
    "J10": pins(((16, 21), "+5V", "V"), ((16, 22), "GND", "G")),
    "D1": pins(((1, 18), "ESP_5V", "K"), ((5, 21), "+5V", "A")),
    "R1": pins(((22, 29), "+3V3", "1"), ((21, 26), "ENC_TX", "2")),
    "R2": pins(((8, 0), "+3V3", "1"), ((8, 5), "ENC_RX", "2")),
    "R3": pins(((18, 1), "PIXEL_3V3", "1"), ((21, 1), "PIXEL_DIN", "2")),
    "C2": pins(((14, 21), "+5V", "+"), ((15, 22), "GND", "-")),
}

LINKS = [
    ("+3V3", (7, 0), (24, 1), "ESP32 to sensor VIN"),
    ("+3V3", (2, 0), (2, 5), "ESP32 to pot high terminal"),
    ("+3V3", (27, 1), (23, 29), "3.3 V to the IR emitter resistor"),
    ("GND", (18, 0), (18, 6), "Join ESP32 J2 grounds"),
    ("GND", (19, 6), (8, 13), "Join ESP32 J1 and J2 grounds"),
    ("GND", (7, 13), (10, 22), "ESP32 to main ground strip"),
    ("GND", (2, 11), (2, 13), "Switch ground"),
    ("GND", (2, 6), (0, 13), "Pot ground"),
    ("GND", (24, 2), (26, 0), "Sensor ground"),
    ("GND", (25, 24), (12, 22), "Motor harness ground"),
    ("GND", (13, 20), (13, 22), "HW-627 IN2 to ground"),
    ("PIXEL_DIN", (22, 1), (4, 23), "330 ohm resistor to NeoPixel DIN"),
    ("MOTOR_PWM", (8, 8), (15, 19), "GPIO25 to HW-627 IN1"),
    ("SENSOR_LED", (8, 9), (24, 7), "GPIO26 to sensor LED"),
    ("ENC_RX", (7, 5), (24, 25), "GPIO35 to optical receiver"),
    ("SCL", (18, 2), (24, 4), "GPIO22 to sensor SCL"),
]
USB = [("V", "+5V", (7.15, 24.35), PARTS["J10"][0][1]),
       ("G", "GND", (4.85, 24.35), PARTS["J10"][1][1])]
USB_TEXT = "V to Q22 (+5 V)    |    G to Q23 (ground)"
POWER_STRIPS = {(21, x): "+5V" for x in range(20)} | {(22, x): "GND" for x in range(20)}


def stock_edges():
    for y in range(ROWS):
        for x in range(COLUMNS - 1):
            a, b = (x, y), (x + 1, y)
            if a not in CUT_HOLES and b not in CUT_HOLES:
                yield a, b


def draw_stock(ax, *, flipped=False, scale=1):
    def flip(x):
        return COLUMNS - 1 - x if flipped else x

    ax.set_aspect("equal")
    ax.set(xlim=(-2, COLUMNS + 1), ylim=(ROWS + 1.1, -2.4))
    ax.axis("off")
    outline(ax, (-0.5, -0.5), COLUMNS, ROWS, "#8696a9", fill="#f3f6fa", zorder=0)
    for (x, y), (next_x, _) in stock_edges():
        net = POWER_STRIPS.get((y, x))
        color = terminal_color(net) if net else "#8195aa"
        opacity = (0.75 if net else 0.38) if flipped else (0.48 if net else 0.15)
        line(ax, (flip(x), y), (flip(next_x), y), color=color, lw=2.5 * scale,
             alpha=opacity, zorder=1)
    for y in range(ROWS):
        for x in range(COLUMNS):
            if (x, y) in CUT_HOLES:
                ax.add_patch(Circle((flip(x), y), 0.36, edgecolor="#bf263c", facecolor="white",
                                    linewidth=1.1 * scale, zorder=2))
            else:
                ax.add_patch(Circle((flip(x), y), 0.10, facecolor="white",
                                    edgecolor="#899bad", linewidth=0.32, zorder=2))
        label(ax, -1.09, y, f"{y + 1:02d}", fontsize=6.2 * scale)
    for x in range(COLUMNS):
        label(ax, flip(x), -1.12, column_name(x), fontsize=6.2 * scale)


def draw_components(ax, *, scale=1, details=True):
    outline(ax, (4.45, -2.12), 11.1, 3.0, "#27816f", fill="#d7efe7")
    label(ax, 10, -1.63, "ESP32 ANTENNA OVER EDGE", fontsize=7 * scale, weight="bold")
    outline(ax, (4.45, -0.38), 11.1, 19.15, "#8397af", fill="#e6edf5")
    label(ax, 10, 3.5, "ESP32", fontsize=11 * scale, weight="bold")
    label(ax, 10, 16.9, "Programming USB", fontsize=7 * scale)
    outline(ax, (8.66, 17.39), 2.68, 1.52, "#8296a9", fill="#cad7e4")
    outline(ax, (16.57, 18.57), 6.86, 5.86, "#8195ab", fill="#e6edf5")
    label(ax, 20, 18.09, "HW-627", fontsize=8 * scale, weight="bold")

    for x, y, count, name, at in [
        (26, 22, 5, "J5 MOTOR", (25.6, 21.1)),
        (1, 10, 2, "J6 SWITCH", (1.2, 9.0)),
        (1, 21, 3, "J7 PIXEL", (1.2, 20.0)),
        (26, 1, 7, "J8 COLOR", (25.1, 8.1)),
        (1, 4, 3, "J9 POT", (1.2, 3.0)),
    ]:
        outline(ax, (x - 1.16, y - 0.84), 2.44, count + 0.71, "#086f61", fill="#e0f0eb")
        label(ax, *at, name, fontsize=6.6 * scale, weight="bold")

    outline(ax, (4.25, 23.82), 3.5, 5.68, "#2863a1", fill="#e2edf8")
    outline(ax, (4.25, 26.05), 3.5, 3.45, "#2863a1", fill="#bad1e9")
    label(ax, 6.0, 25.6, "J10 USB-C", fontsize=6.7 * scale, weight="bold")
    for ref, dx, dy in [("D1", 0.62, 0.12), ("R1", 0.72, 0.10), ("R2", -0.65, 0), ("R3", 0, -0.48)]:
        a, b = (pin[1] for pin in PARTS[ref])
        line(ax, a, b, color="#8a6033", lw=2.2 * scale, zorder=4)
        label(ax, (a[0] + b[0]) / 2 + dx, (a[1] + b[1]) / 2 + dy,
              ref, color="#7d4d22", fontsize=7 * scale)
    ax.add_patch(Circle((14.5, 21.5), 1.55, edgecolor="#8a6033", facecolor="#f6ecd7", zorder=5))
    label(ax, 14.5, 22.2, "C2", color="#7d4d22", fontsize=6.6 * scale)

    for ref, part in PARTS.items():
        for pin, (x, y), net, name in part:
            color = terminal_color(net)
            if pin == "1":
                outline(ax, (x - 0.27, y - 0.27), 0.54, 0.54, color, fill=color, zorder=7)
            else:
                ax.add_patch(Circle((x, y), 0.21, color=color, zorder=7))
            if details and ref in ("J1", "J2", "J3", "J4"):
                offset = {"J1": 0.50, "J2": -0.53, "J3": 0.44, "J4": -0.50}[ref]
                label(ax, x + offset, y, name, fontsize=5.1 * scale,
                      ha="left" if offset > 0 else "right")
    for x, y, value in [(1.0, 17.53, "K"), (14.0, 20.7, "+"), (16, 20.55, "V"),
                        (16, 22.55, "G"), (4.90, 24.35, "G"), (7.10, 24.35, "V")]:
        label(ax, x, y, value, fontsize=6.6 * scale, weight="bold")


def component_page():
    fig = figure("Classic Veroboard assembly",
                 "Component side. Copper strips run left to right underneath the board.")
    ax = fig.add_axes([0.075, 0.17, 0.85, 0.70])
    draw_stock(ax)
    draw_components(ax)
    draw_links(ax, LINKS)
    fig.text(0.10, 0.108, "Filled square = pin 1    |    Hollow ring = jumper end", fontsize=10, color=INK)
    fig.text(0.10, 0.08, "Mount the ESP32 with its antenna projecting over the row 01 edge.", fontsize=10, color=INK)
    return fig


def cut_page():
    fig = figure("Classic Veroboard cuts", "Copper side. Flip left to right and keep row 01 at the top.")
    ax = fig.add_axes([0.075, 0.265, 0.85, 0.63])
    draw_stock(ax, flipped=True)
    for i, (_, holes) in enumerate(CUT_GROUPS):
        a, b = holes[0], holes[-1]
        consecutive = a[0] == b[0] and b[1] - a[1] + 1 == len(holes)
        text = (f"{hole_name(a)} through {hole_name(b)}" if consecutive
                else ", ".join(map(hole_name, holes)))
        x = 0.10 if i < 3 else 0.51
        fig.text(x, 0.223 - (i % 3) * 0.035, text, fontsize=10, color=INK)
    fig.text(0.10, 0.085, "Remove copper around each red-marked hole. Keep adjacent pads intact.",
             fontsize=10, color="#bf263c", weight="bold")
    return fig


def template_page():
    fig = figure("Classic Veroboard 1:1 templates", "Print Actual Size (100%). Verify the 25.4 mm line.")
    w = (COLUMNS + 3) * PITCH / 25.4 / 8.5
    h = (ROWS + 3.5) * PITCH / 25.4 / 11
    for left, flipped in [(0.075, False), (0.54, True)]:
        fig.text(left + 0.038, 0.837, "Copper side" if flipped else "Component side",
                 fontsize=12, color=INK, weight="bold")
        ax = fig.add_axes([left, 0.822 - h, w, h])
        draw_stock(ax, flipped=flipped, scale=0.70)
        if not flipped:
            draw_components(ax, scale=0.67)
            draw_links(ax, LINKS)
    fig.add_artist(plt.Line2D([0.12, 0.12 + 1 / 8.5], [0.435, 0.435], color=INK, linewidth=1.1))
    fig.text(0.12, 0.412, "25.4 mm", fontsize=9, color=INK)
    fig.text(0.12, 0.349, "28 holes per strip, 30 strips, 2.54 mm pitch", fontsize=12,
             weight="bold", color=INK)
    fig.text(0.12, 0.315, "Use a single-sided board with unbroken strips before making the red-marked cuts.",
             fontsize=10, color=INK)
    return fig


if __name__ == "__main__":
    power = (((x, y), net) for (y, x), net in POWER_STRIPS.items())
    check_layout(PARTS, LINKS, COLUMNS, ROWS, stock_edges(), len(CUT_HOLES), power, CUT_HOLES)
    write_tables(ROOT, PARTS, LINKS)
    with PdfPages(ROOT / "BallPoint_Veroboard.pdf", metadata={"Title": "BallPoint on classic Veroboard"}) as pdf:
        for page in (component_page(), wire_page(LINKS, draw_stock, draw_components, USB, power=True),
                     wire_page(LINKS, draw_stock, draw_components, USB, power=False),
                     cut_page(), template_page(), jumper_page(LINKS, USB_TEXT)):
            pdf.savefig(page)
            plt.close(page)
