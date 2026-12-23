"""Generate the compact receiver carrier using KiCad 9's Python."""

from collections import defaultdict
from heapq import heappop, heappush
import json
import math
from pathlib import Path
import sys
from uuid import NAMESPACE_URL, uuid5

import pcbnew as k


ROOT = Path(__file__).resolve().parent
LIB = Path(sys.executable).resolve().parent.parent / 'share/kicad/footprints'
BOARD_WIDTH = 75.5
BOARD_LENGTH = 101.0
OUTLINE = [(0, 0), (7, 0), (7, 9.5), (46, 9.5), (46, 0),
           (BOARD_WIDTH, 0), (BOARD_WIDTH, BOARD_LENGTH), (0, BOARD_LENGTH)]
STEP = 0.5
CLEARANCE = 0.50
WIDTHS = {'GND': 1.5, '+5V': 1.5, 'ESP_5V': 1.2, 'MOTOR_A': 1.5, 'MOTOR_B': 1.5}
VIA_DIAMETER = 2.1
VIA_DRILL = 0.8
LAYERS = (k.F_Cu, k.B_Cu)


def uid(key):
    return str(uuid5(NAMESPACE_URL, 'ballpoint-receiver/' + key))


def xy(point):
    return k.VECTOR2I(*(k.FromMM(value + 25) for value in point))


def mm(point):
    return tuple(round(k.ToMM(value) - 25, 4) for value in (point.x, point.y))


def width(net):
    return WIDTHS.get(net, 0.8)


def socket(count):
    return f'Connector_PinSocket_2.54mm:PinSocket_1x{count:02}_P2.54mm_Vertical'


def xh(count):
    return f'Connector_JST:JST_XH_B{count}B-XH-A_1x{count:02}_P2.50mm_Vertical'


RES = 'Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal'
USB_LANDS = 'BallPoint:USB_C_Teansic_Power_Lands'
DIODE = 'Diode_THT:D_DO-201AD_P12.70mm_Horizontal'


class Carrier:
    def __init__(self):
        self.board = k.BOARD()
        self.board.SetCopperLayerCount(2)
        self.parts = {}
        self.nets = {}
        self.pads = []
        self.surface_pads = set()
        self.traces = []
        self.vias = []

    def net(self, name):
        if name not in self.nets:
            self.nets[name] = k.NETINFO_ITEM(self.board, name)
            self.board.Add(self.nets[name])
        return self.nets[name]

    def part(self, ref, value, footprint, point, rotation, pins):
        library, name = footprint.split(':')
        library_root = ROOT if library == 'BallPoint' else LIB
        fp = k.FootprintLoad(str(library_root / (library + '.pretty')), name)
        if fp is None:
            raise ValueError(footprint)
        fp.SetFPIDAsString(footprint)
        fp.SetReference(ref)
        fp.SetValue(value)
        fp.SetPosition(xy(point))
        fp.SetOrientationDegrees(rotation)
        instance = k.KIID_PATH()
        instance.push_back(k.KIID(uid('sheet')))
        instance.push_back(k.KIID(uid(ref)))
        fp.SetPath(instance)
        fp.Value().SetVisible(False)
        if ref.startswith(('J', 'H')):
            fp.Reference().SetVisible(False)
        self.board.Add(fp)
        self.parts[ref] = (value, footprint, pins)
        for pad in fp.Pads():
            number = pad.GetNumber()
            if number and number not in pins:
                raise ValueError(f'{ref}.{number} has no pin assignment')
            name, net = pins.get(number, ('', ''))
            if number:
                pad.SetNet(self.net(net or f'unconnected-({ref}-{name}-Pad{number})'))
            center = mm(pad.GetPosition())
            if pad.GetAttribute() == k.PAD_ATTRIB_SMD:
                self.surface_pads.add(center)
            size = pad.GetSize()
            radius = max(k.ToMM(size.x), k.ToMM(size.y)) / 2
            # Most round pads are under 1 mm in radius. Enclose oval pads conservatively.
            if pad.GetShape() == k.PAD_SHAPE_RECT:
                radius *= math.sqrt(2)
            self.pads.append((center, radius, ref, number))
        return fp

    def track(self, a, b, net, layer, track_width):
        if a == b:
            return
        trace = k.PCB_TRACK(self.board)
        trace.SetStart(xy(a))
        trace.SetEnd(xy(b))
        trace.SetLayer(LAYERS[layer])
        trace.SetWidth(k.FromMM(track_width))
        trace.SetNet(self.net(net))
        self.board.Add(trace)
        self.traces.append((a, b, net, layer, track_width))

    def via(self, at, net):
        if (at, net) in self.vias:
            return
        via = k.PCB_VIA(self.board)
        via.SetPosition(xy(at))
        via.SetViaType(k.VIATYPE_THROUGH)
        via.SetLayerPair(k.F_Cu, k.B_Cu)
        via.SetWidth(k.FromMM(VIA_DIAMETER))
        via.SetDrill(k.FromMM(VIA_DRILL))
        via.SetNet(self.net(net))
        self.board.Add(via)
        self.vias.append((at, net))

    def line(self, a, b, layer):
        edge = k.PCB_SHAPE()
        edge.SetShape(k.SHAPE_T_SEGMENT)
        edge.SetStart(xy(a))
        edge.SetEnd(xy(b))
        edge.SetLayer(layer)
        edge.SetWidth(k.FromMM(0.15))
        self.board.Add(edge)

    def label(self, label, point):
        item = k.PCB_TEXT(self.board)
        item.SetText(label)
        item.SetTextSize(k.VECTOR2I(k.FromMM(1.25), k.FromMM(1.25)))
        item.SetTextThickness(k.FromMM(0.18))
        item.SetPosition(xy(point))
        item.SetLayer(k.F_SilkS)
        self.board.Add(item)

    def pins_for_net(self, net):
        return [point for point, _, ref, pin in self.pads
                if self.parts[ref][2].get(pin, ('', ''))[1] == net]

def pin_names(names, connections):
    return {str(i): (name, connections.get(name, '')) for i, name in enumerate(names, 1)}


def labeled_pins(names, nets):
    return {str(i): (name, net) for i, (name, net) in enumerate(zip(names, nets, strict=True), 1)}


def populate(carrier):
    left = '3V3 EN VP VN IO34 IO35 IO32 IO33 IO25 IO26 IO27 IO14 IO12 GND IO13 SD2 SD3 CMD 5V'.split()
    right = 'GND IO23 IO22 TX0 RX0 IO21 GND IO19 IO18 IO5 IO17 IO16 IO4 IO0 IO2 IO15 SD1 SD0 CLK'.split()
    esp = {'3V3': '+3V3', 'GND': 'GND', 'IO34': 'POT', 'IO35': 'ENC_RX', 'IO25': 'MOTOR_PWM',
           'IO26': 'SENSOR_LED', 'IO27': 'SWITCH', '5V': 'ESP_5V', 'IO23': 'PIXEL_3V3',
           'IO22': 'SCL', 'IO21': 'SDA'}
    carrier.part('J1', 'ESP32 DevKitC left', socket(19), (14, 12), 0, pin_names(left, esp))
    carrier.part('J2', 'ESP32 DevKitC right', socket(19), (39.4, 12), 0, pin_names(right, esp))
    driver = {'OUT1': 'MOTOR_A', 'OUT2': 'MOTOR_B', 'IN1': 'MOTOR_PWM', 'IN2': 'GND',
              'VCC': '+5V', 'GND': 'GND'}
    carrier.part('J3', 'DRV8833 HW-627 inputs', socket(6), (50.3, 64), 0,
                 pin_names('IN1 IN2 VCC GND IN3 IN4'.split(), driver))
    carrier.part('J4', 'DRV8833 HW-627 outputs', socket(6), (65.54, 64), 0,
                 pin_names('ULT OUT4 OUT3 OUT2 OUT1 EEP'.split(), driver))

    carrier.part('J5', 'MOTOR + ENCODER', xh(5), (70.5, 81.5), 90,
                 labeled_pins(['IR_TX', 'IR_RX', 'GND', 'OUT1', 'OUT2'],
                              ['ENC_TX', 'ENC_RX', 'GND', 'MOTOR_A', 'MOTOR_B']))
    carrier.part('J6', 'LOCAL SWITCH', xh(2), (5.5, 47), -90,
                 labeled_pins(['SW', 'GND'], ['SWITCH', 'GND']))
    carrier.part('J7', 'NEOPIXEL', xh(3), (56.5, 6), 0,
                 labeled_pins(['5V', 'DIN', 'GND'], ['+5V', 'PIXEL_DIN', 'GND']))
    carrier.part('J8', 'TCS34725', xh(7), (66, 13), -90,
                 labeled_pins(['LED', 'INT', 'SDA', 'SCL', '3V3', 'GND', 'VIN'],
                              ['SENSOR_LED', '', 'SDA', 'SCL', '', 'GND', '+3V3']))
    carrier.part('J9', 'SPEED POT', xh(3), (5.5, 30), -90,
                 labeled_pins(['3V3', 'WIPER', 'GND'], ['+3V3', 'POT', 'GND']))
    carrier.part('J10', 'USB-C 5V solder lands', USB_LANDS, (35, 90), 0,
                 labeled_pins(['V', 'G'], ['+5V', 'GND']))
    carrier.part('D1', '1N5822 ESP32 supply isolation', DIODE, (14, 65), -90,
                 labeled_pins(['K', 'A'], ['ESP_5V', '+5V']))
    carrier.part('R1', '470R IR emitter', RES, (59, 89), 0,
                 labeled_pins(['1', '2'], ['+3V3', 'ENC_TX']))
    carrier.part('R2', '10k encoder pull-up', RES, (21, 19), -90,
                 labeled_pins(['1', '2'], ['+3V3', 'ENC_RX']))
    carrier.part('R3', '330R NeoPixel series', RES, (51, 16.5), 90,
                 labeled_pins(['1', '2'], ['PIXEL_3V3', 'PIXEL_DIN']))
    carrier.part('C2', '100uF 10V motor bulk', 'Capacitor_THT:CP_Radial_D8.0mm_P3.50mm',
                 (56.5, 82.5), 0, labeled_pins(['+', '-'], ['+5V', 'GND']))
    for i, point in enumerate([(3.5, 5), (71.5, 4.5), (5, 95.5), (70, 95.5)], 1):
        carrier.part(f'H{i}', 'M3 mounting', 'MountingHole:MountingHole_3.2mm_M3', point, 0, {})


def grid(point):
    return tuple(round(axis / STEP) for axis in point)


def point(node):
    return tuple(axis * STEP for axis in node)


def mark_line(blocked, a, b, radius):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    length2 = dx * dx + dy * dy
    for gx in range(math.floor((min(ax, bx) - radius) / STEP), math.ceil((max(ax, bx) + radius) / STEP) + 1):
        for gy in range(math.floor((min(ay, by) - radius) / STEP), math.ceil((max(ay, by) + radius) / STEP) + 1):
            x, y = gx * STEP - ax, gy * STEP - ay
            fraction = min(1, max(0, (x * dx + y * dy) / length2)) if length2 else 0
            if (x - fraction * dx) ** 2 + (y - fraction * dy) ** 2 < radius**2:
                blocked.add((gx, gy))


def obstacles(carrier, net, layer, track_width, for_via=False):
    blocked = set()
    gap = CLEARANCE + track_width / 2 + 0.16
    for center, radius, ref, pin in carrier.pads:
        if layer == 1 and center in carrier.surface_pads:
            continue
        if for_via or carrier.parts[ref][2].get(pin, ('', ''))[1] != net:
            mark_line(blocked, center, center, radius + gap)
    for a, b, other, side, trace_width in carrier.traces:
        if side == layer and other != net:
            mark_line(blocked, a, b, trace_width / 2 + gap)
    for at, other in carrier.vias:
        if other != net:
            mark_line(blocked, at, at, VIA_DIAMETER / 2 + gap)
    return blocked


def valid_point(node):
    x, y = point(node)
    edge = 1.8
    return (edge <= x <= BOARD_WIDTH - edge and edge <= y <= BOARD_LENGTH - edge
            and not (7 - edge < x < 46 + edge and y < 9.5 + edge))


def find_path(blocked, via_blocked, start, end, layers, surface_pads):
    start_layers = (0,) if start in surface_pads and 0 in layers else layers
    end_layers = (0,) if end in surface_pads and 0 in layers else layers
    if (start in surface_pads or end in surface_pads) and 0 not in layers:
        return []
    start, end = grid(start), grid(end)
    origins = [(*start, layer) for layer in start_layers if start not in blocked[layer]]
    targets = {(*end, layer) for layer in end_layers if end not in blocked[layer]}
    history = {origin: None for origin in origins}
    cost = {origin: 0 for origin in origins}
    queue = [(math.dist(start, end), origin) for origin in origins]
    steps = ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1))
    layer_cost = (1, 2.5) if len(layers) == 2 else (1, 1)
    while queue:
        _, current = heappop(queue)
        if current in targets:
            path = []
            while current is not None:
                path.append((point(current[:2]), current[2]))
                current = history[current]
            return list(reversed(path))
        x0, y0, layer = current
        choices = []
        for dx, dy in steps:
            x, y = x0 + dx, y0 + dy
            if not valid_point((x, y)) or (x, y) in blocked[layer]:
                continue
            if dx and dy and ((x, y0) in blocked[layer] or (x0, y) in blocked[layer]):
                continue
            choices.append(((x, y, layer), layer_cost[layer] * (math.sqrt(2) if dx and dy else 1)))
        if len(layers) == 2 and (x0, y0) not in via_blocked and (x0, y0) not in blocked[1 - layer]:
            choices.append(((x0, y0, 1 - layer), 34))
        for target, step_cost in choices:
            distance = cost[current] + step_cost
            if distance < cost.get(target, math.inf):
                cost[target] = distance
                history[target] = current
                heappush(queue, (distance + math.dist(target[:2], end), target))
    return []


def step_sign(delta):
    return (delta > 0) - (delta < 0)


def clear_segment(start, end, blocked):
    x, y = start
    dx, dy = step_sign(end[0] - x), step_sign(end[1] - y)
    while (x, y) != end:
        nx, ny = x + dx, y + dy
        if (nx, ny) in blocked or not valid_point((nx, ny)):
            return False
        if dx and dy and ((nx, y) in blocked or (x, ny) in blocked):
            return False
        x, y = nx, ny
    return True


def direct_corners(start, end):
    dx, dy = end[0] - start[0], end[1] - start[1]
    diagonal = min(abs(dx), abs(dy))
    if diagonal == 0 or abs(dx) == abs(dy):
        return ((start, end),)
    offset = diagonal * step_sign(dx), diagonal * step_sign(dy)
    return ((start, (start[0] + offset[0], start[1] + offset[1]), end),
            (start, (end[0] - offset[0], end[1] - offset[1]), end))


def smooth(path, blocked):
    # Replace clear stair steps with one straight run or one diagonal and one straight run.
    nodes = [grid(at) for at in path]
    result = [nodes[0]]
    index = 0
    while index < len(nodes) - 1:
        for last in range(len(nodes) - 1, index, -1):
            candidates = direct_corners(nodes[index], nodes[last])
            route = next((corners for corners in candidates
                          if all(clear_segment(a, b, blocked) for a, b in zip(corners, corners[1:]))), None)
            if route:
                result.extend(route[1:])
                index = last
                break
        else:
            raise ValueError(f'Existing grid path is blocked at {nodes[index]}')
    return [point(node) for node in result]


def add_track_run(carrier, net, layer, track_width, start, path, end, blocked):
    points = [start, *smooth(path, blocked), end]
    for a, b in zip(points, points[1:]):
        carrier.track(a, b, net, layer, track_width)


def connect(carrier, net, starts, end, layers=(0, 1), track_width=None):
    track_width = width(net) if track_width is None else track_width
    blocked = [obstacles(carrier, net, layer, track_width) for layer in range(2)]
    via_blocked = set()
    if len(layers) == 2:
        for layer in layers:
            via_blocked.update(obstacles(carrier, net, layer, VIA_DIAMETER, for_via=True))
    for start in sorted(starts, key=lambda origin: math.dist(origin, end)):
        path = find_path(blocked, via_blocked, start, end, layers, carrier.surface_pads)
        if not path:
            continue
        layer = path[0][1]
        run_start = start
        run = []
        for at, side in path:
            if side != layer:
                add_track_run(carrier, net, layer, track_width, run_start, run, at, blocked[layer])
                carrier.via(at, net)
                run_start = at
                run = []
                layer = side
            run.append(at)
        add_track_run(carrier, net, layer, track_width, run_start, run, end, blocked[layer])
        return
    raise ValueError(f'Could not route {net} from {starts} to {end}')


def route(carrier):
    order = ['MOTOR_A', 'MOTOR_B', 'MOTOR_PWM', '+5V', 'ESP_5V', 'SCL', 'SDA', 'PIXEL_DIN',
             'PIXEL_3V3', 'POT', 'SWITCH', 'ENC_RX', 'SENSOR_LED', 'ENC_TX', '+3V3']
    # Keep the motor supply return on bottom copper, independent of the zone-fill necks.
    usb_ground, = [pad for pad in carrier.pins_for_net('GND') if pad in carrier.surface_pads]
    ground_vias = [(32, 82.5), (29.5, 82.5)]
    carrier.track(usb_ground, ground_vias[0], 'GND', 0, width('GND'))
    for via in ground_vias:
        carrier.via(via, 'GND')
    for layer in (0, 1):
        carrier.track(*ground_vias, 'GND', layer, width('GND'))
    connect(carrier, 'GND', ground_vias, (50.3, 71.62), layers=(1,))
    connect(carrier, 'GND', [(50.3, 71.62)], (60, 82.5), layers=(1,))
    for net in order:
        terminals = carrier.pins_for_net(net)
        reached = terminals[:1]
        pending = terminals[1:]
        while pending:
            b = min(pending, key=lambda end: min(math.dist(start, end) for start in reached))
            pending.remove(b)
            connect(carrier, net, reached, b)
            reached.append(b)


def bridge_ground_islands(carrier, board):
    fill = next(iter(board.Zones())).GetFilledPolysList(k.B_Cu)
    islands = defaultdict(list)
    for position in carrier.pins_for_net('GND'):
        if position in carrier.surface_pads:
            continue
        for i in range(fill.OutlineCount()):
            if fill.Outline(i).PointInside(xy(position)):
                islands[i].append(position)
                break
        else:
            islands[('pad', position)].append(position)
    groups = sorted(islands.values(), key=len, reverse=True)
    main = groups[0]
    for separate in groups[1:]:
        b = min(separate, key=lambda end: min(math.dist(start, end) for start in main))
        connect(carrier, 'GND', main, b, track_width=0.8)
        main.extend(separate)


def fill_ground(carrier):
    zone = k.ZONE(carrier.board)
    zone.SetLayer(k.B_Cu)
    zone.SetNet(carrier.net('GND'))
    zone.SetLocalClearance(k.FromMM(CLEARANCE))
    zone.SetMinThickness(k.FromMM(0.8))
    zone.SetPadConnection(k.ZONE_CONNECTION_FULL)
    zone.SetIslandRemovalMode(k.ISLAND_REMOVAL_MODE_ALWAYS)
    outline = zone.Outline()
    outline.NewOutline()
    for x, y in OUTLINE:
        pos = xy((x, y))
        outline.Append(pos.x, pos.y)
    carrier.board.Add(zone)


def make_board():
    carrier = Carrier()
    populate(carrier)
    for a, b in zip(OUTLINE, OUTLINE[1:] + OUTLINE[:1]):
        carrier.line(a, b, k.Edge_Cuts)
    for text, location in [('BALLPOINT RECEIVER D', (32, 77)), ('ESP32 ANTENNA', (26, 11)),
                           ('J10 USB-C 5V', (35, 80)), ('J5', (71, 86.0)),
                           ('J6 SW', (6, 53)), ('J9 POT', (6, 24)), ('J7 PIXEL', (59, 2.1)),
                           ('J8 TCS34725', (67, 32)),
                           ('HW-627', (57, 60)), ('J1', (14, 60)), ('J2', (39.4, 60)),
                           ('J3', (50.3, 61.5)), ('J4', (65.54, 61.5))]:
        carrier.label(text, location)
    route(carrier)
    fill_ground(carrier)
    pcb_path = str(ROOT / 'BallPoint_Receiver.kicad_pcb')
    k.SaveBoard(pcb_path, carrier.board)
    board = k.LoadBoard(pcb_path)
    k.ZONE_FILLER(board).Fill(board.Zones())
    bridge_ground_islands(carrier, board)
    k.SaveBoard(pcb_path, carrier.board)
    board = k.LoadBoard(pcb_path)
    k.ZONE_FILLER(board).Fill(board.Zones())
    k.SaveBoard(pcb_path, board)
    print(f'{len(carrier.parts)} footprints, {len(carrier.traces)} etched segments, {len(carrier.vias)} vias')
    return carrier


def quoted(value):
    return json.dumps(value, ensure_ascii=False)


def effects(size=1.1, extra=''):
    return f'(effects (font (size {size} {size})) {extra})'


def symbol_property(key, value, x, y, extra=''):
    return f'(property {quoted(key)} {quoted(value)} (at {x} {y} 0) {effects(extra=extra)})'


def symbol_definition(ref, value, fp, pins, embedded):
    name = f'Receiver:{ref}' if embedded else ref
    height = max(2.54, len(pins) * 2.54 / 2)
    reference = ref.rstrip('0123456789')
    bom = 'no' if ref.startswith('H') else 'yes'
    items = [f'(symbol {quoted(name)} (pin_names (offset 0.9)) (exclude_from_sim no) (in_bom {bom}) (on_board yes)',
             symbol_property('Reference', reference, 0, height + 2.54),
             symbol_property('Value', value, 0, height + 5.08),
             symbol_property('Footprint', fp, 0, 0, '(hide yes)'),
             f'(symbol "{ref}_0_1" (rectangle (start -7.62 {height}) (end 7.62 {-height})'
             ' (stroke (width 0.254) (type default)) (fill (type background))))',
             f'(symbol "{ref}_1_1"']
    for index, (number, (label, _)) in enumerate(pins.items()):
        y = (len(pins) - 1 - 2 * index) * 1.27
        items.append(f'(pin passive line (at -12.7 {y} 0) (length 5.08)'
                     f' (name {quoted(label)} {effects(1.05)}) (number {quoted(number)} {effects(0.9)}))')
    items.append('))')
    return '\n'.join(items)


def schematic(carrier):
    parts = list(carrier.parts.items())
    sch = ['(kicad_sch (version 20250114) (generator "BallPoint") (generator_version "9.0")',
           f'(uuid "{uid("sheet")}") (paper "A3")',
           '(title_block (title "BallPoint Receiver Carrier") (rev "D")',
           '(comment 1 "75.5 x 101 mm - two-sided copper")',
           '(comment 2 "Protected USB power bank, regulated 5 V input"))',
           '(lib_symbols']
    library = ['(kicad_symbol_lib (version 20241209) (generator "BallPoint")']
    for ref, (value, fp, pins) in parts:
        sch.append(symbol_definition(ref, value, fp, pins, embedded=True))
        library.append(symbol_definition(ref, value, fp, pins, embedded=False))
    sch.append(')')
    for index, (ref, (value, fp, pins)) in enumerate(parts):
        x = 44.45 + index % 6 * 63.5
        y = 50.8 + index // 6 * 60.96
        height = max(2.54, len(pins) * 2.54 / 2)
        bom = 'no' if ref.startswith('H') else 'yes'
        sch += [f'(symbol (lib_id "Receiver:{ref}") (at {x} {y} 0) (unit 1)'
                f' (exclude_from_sim no) (in_bom {bom}) (on_board yes) (dnp no)',
                f'(uuid "{uid(ref)}")',
                symbol_property('Reference', ref, x, y - height - 4),
                symbol_property('Value', value, x, y - height - 2),
                symbol_property('Footprint', fp, x, y, '(hide yes)')]
        for number in pins:
            sch.append(f'(pin "{number}" (uuid "{uid(ref + number)}"))')
        sch.append(f'(instances (project "BallPoint_Receiver" (path "/{uid("sheet")}"'
                   f' (reference "{ref}") (unit 1)))))')
        for index, (number, (_, net)) in enumerate(pins.items()):
            pin_y = round(y - (len(pins) - 1 - 2 * index) * 1.27, 4)
            pin_x = round(x - 12.7, 4)
            if net:
                label_x = round(pin_x - 5.08, 4)
                sch.append(f'(wire (pts (xy {pin_x} {pin_y}) (xy {label_x} {pin_y}))'
                           f' (stroke (width 0) (type default)) (uuid "{uid(ref + number + "wire")}"))')
                sch.append(f'(global_label {quoted(net)} (shape passive) (at {label_x} {pin_y} 180)'
                           f' {effects(1, "(justify right bottom)")} (uuid "{uid(ref + number + "label")}"))')
            else:
                sch.append(f'(no_connect (at {pin_x} {pin_y}) (uuid "{uid(ref + number + "nc")}"))')
    sch += [f'(sheet_instances (path "/" (page "1")))', ')']
    (ROOT / 'BallPoint_Receiver.kicad_sch').write_text('\n'.join(sch) + '\n', encoding='utf-8')
    (ROOT / 'Receiver.kicad_sym').write_text('\n'.join(library + [')']) + '\n', encoding='utf-8')
    (ROOT / 'sym-lib-table').write_text('(sym_lib_table (version 7) (lib (name "Receiver") (type "KiCad")'
                                       ' (uri "${KIPRJMOD}/Receiver.kicad_sym") (options "") (descr "")))\n',
                                       encoding='utf-8')


def project_settings():
    data = {
        'meta': {'filename': 'BallPoint_Receiver.kicad_pro', 'version': 3},
        'board': {'design_settings': {'meta': {'version': 2},
                                      'rules': {'min_clearance': CLEARANCE,
                                                'min_track_width': 0.8,
                                                'min_copper_edge_clearance': 0.6}}},
        'net_settings': {'classes': [{'name': 'Default', 'clearance': CLEARANCE, 'track_width': 0.8}],
                         'meta': {'version': 4}, 'netclass_patterns': []},
        'schematic': {'meta': {'version': 1}},
        'sheets': [[uid('sheet'), 'Root']],
    }
    (ROOT / 'BallPoint_Receiver.kicad_pro').write_text(json.dumps(data, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    project_settings()
    carrier = make_board()
    schematic(carrier)
    rows = ['Via,Signal,X mm from left,Y mm from top,Drill mm']
    rows.extend(f'V{i},{net},{x:.2f},{y:.2f},{VIA_DRILL:.2f}'
                for i, ((x, y), net) in enumerate(sorted(carrier.vias), 1))
    (ROOT / 'via-stitching.csv').write_text('\n'.join(rows) + '\n', encoding='utf-8')
