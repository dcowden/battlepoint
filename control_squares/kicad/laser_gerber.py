"""Read the RS-274X subset used by KiCad's PCB and paste plots."""

from dataclasses import dataclass, field
from math import atan2, ceil, cos, hypot, pi, sin
import re


def circle(center, radius):
    x, y = center
    count = max(32, min(360, ceil(2*pi*radius/.05)))
    return [(x+radius*cos(2*pi*i/count), y+radius*sin(2*pi*i/count))
            for i in range(count)]


def stroke(points, width):
    radius = width/2
    for start, end in zip(points, points[1:]):
        ax, ay = start
        bx, by = end
        length = hypot(bx-ax, by-ay)
        if length:
            dx, dy = (by-ay)*radius/length, (ax-bx)*radius/length
            yield [(ax+dx, ay+dy), (bx+dx, by+dy),
                   (bx-dx, by-dy), (ax-dx, ay-dy)]
    for point in points:
        yield circle(point, radius)


def arc(start, end, offset, clockwise):
    x, y = start[0] + offset[0], start[1] + offset[1]
    radius = hypot(*offset)
    a = atan2(start[1]-y, start[0]-x)
    b = atan2(end[1]-y, end[0]-x)
    span = ((a-b if clockwise else b-a) % (2*pi)) or 2*pi
    count = max(2, ceil(span*radius/.05), ceil(span/(pi/36)))
    turn = -span if clockwise else span
    return [start] + [(x+radius*cos(a+turn*i/count), y+radius*sin(a+turn*i/count))
                      for i in range(1, count)] + [end]


def flash(kind, sizes, center):
    x, y = center
    if kind == 'C' and len(sizes) == 1:
        return [circle(center, sizes[0]/2)]
    if kind in ('R', 'O') and len(sizes) == 2:
        w, h = sizes
        if kind == 'R':
            return [[(x-w/2,y-h/2),(x+w/2,y-h/2),(x+w/2,y+h/2),(x-w/2,y+h/2)]]
        if w >= h:
            return list(stroke([(x-(w-h)/2,y),(x+(w-h)/2,y)],h))
        return list(stroke([(x,y-(h-w)/2),(x,y+(h-w)/2)],w))
    if kind == 'RoundRect' and len(sizes) in (9, 10) and (len(sizes) == 9 or not sizes[9]):
        r, *corners = sizes[:9]
        corners = list(zip(corners[::2], corners[1::2]))
        points = [(x+dx, y+dy) for dx,dy in corners]
        return [points, *stroke(points+[points[0]],2*r)]
    raise ValueError(f'Unsupported Gerber aperture {kind} ({sizes})')


@dataclass
class Drawing:
    areas: list = field(default_factory=list)
    centerlines: list = field(default_factory=list)
    has_non_strokes: bool = False
    flashes: list = field(default_factory=list)
    has_regions: bool = False


def read_gerber(text, label):
    """Return ordered paint operations and geometrical stroke centerlines in mm."""
    drawing = Drawing()
    apertures = {}
    unit = 1.0
    decimals = None
    position, operation = (0, 0), None
    dark, mode, tool = True, 1, None
    region = None
    finished = False
    try:
        for block in re.findall(r'%[^%]*%|[^%*]+\*', text):
            if block.startswith('%'):
                cmd = ''.join(block[1:-1].split()).rstrip('*')
                if fmt := re.fullmatch(r'FSLAX\d(\d)Y\d(\d)', cmd):
                    decimals = (int(fmt[1]), int(fmt[2]))
                elif cmd in ('MOMM', 'MOIN'):
                    unit = 1.0 if cmd == 'MOMM' else 25.4
                elif cmd in ('LPD', 'LPC'):
                    dark = cmd == 'LPD'
                elif ap := re.fullmatch(r'ADD(\d+)([^,]+),(.+)', cmd):
                    apertures[int(ap[1])] = (ap[2], tuple(float(n)*unit for n in ap[3].split('X')))
                elif cmd.startswith(('TF','TA','TO','TD','AMRoundRect*')):
                    continue
                else:
                    raise ValueError(f'Unsupported Gerber parameter {cmd[:90]}')
                continue

            cmd = ''.join(block.split()).rstrip('*')
            if not cmd or cmd.startswith('G04'):
                continue
            if cmd == 'M02':
                finished = True
                break
            if cmd == 'G36':
                if region is not None:
                    raise ValueError('Nested region')
                region = []
                drawing.has_non_strokes = True
                drawing.has_regions = True
                continue
            if cmd == 'G37' and region is not None:
                if not region or any(len(p) < 3 or p[0] != p[-1] for p in region):
                    raise ValueError('Open Gerber region')
                drawing.areas.append((dark, region))
                region = None
                continue
            if cmd in ('G75','G74'):
                if cmd == 'G74':
                    raise ValueError('Single-quadrant arcs are unsupported')
                continue
            if cmd.startswith(('G01','G02','G03')):
                mode, cmd = int(cmd[1:3]), cmd[3:]
                if not cmd:
                    continue
            if cmd.startswith('G54'):
                cmd = cmd[3:]
            if match := re.fullmatch(r'D(\d+)', cmd):
                number = int(match[1])
                if number >= 10:
                    tool = apertures[number]
                else:
                    operation = number
                continue
            fields = re.findall(r'([XYIJD])([+-]?\d+)', cmd)
            if not fields or ''.join(f'{key}{val}' for key,val in fields) != cmd or decimals is None:
                raise ValueError(f'Unsupported Gerber command {cmd[:90]}')
            data = {key: int(val) for key,val in fields}
            operation = data.get('D', operation)
            scale_x, scale_y = (unit/10**n for n in decimals)
            nxt = (data['X']*scale_x if 'X' in data else position[0],
                   data['Y']*scale_y if 'Y' in data else position[1])
            if operation == 2:
                if region is not None:
                    region.append([nxt])
            elif operation == 3 and tool is not None and region is None:
                polygons = flash(*tool, nxt)
                drawing.areas.extend((dark, [p]) for p in polygons)
                drawing.flashes.append((dark, polygons))
                drawing.has_non_strokes = True
            elif operation == 1:
                if mode != 1 and not (data.get('I',0) or data.get('J',0)):
                    raise ValueError('Arc has no center offset')
                points = ([position,nxt] if mode == 1 else
                          arc(position,nxt,(data.get('I',0)*scale_x, data.get('J',0)*scale_y),mode==2))
                if region is not None:
                    if not region:
                        region.append([position])
                    region[-1].extend(points[1:])
                else:
                    if not tool or tool[0] != 'C' or len(tool[1]) != 1:
                        raise ValueError('Expected a circular stroke aperture')
                    drawing.centerlines.append(points)
                    drawing.areas.extend((dark, [p]) for p in stroke(points, tool[1][0]))
            else:
                raise ValueError(f'Missing aperture or draw operation in {cmd[:60]}')
            position = nxt
        if region is not None or not finished:
            raise ValueError('Incomplete Gerber')
    except (KeyError, ValueError) as error:
        raise ValueError(f'{label}: {error}') from error
    return drawing


def paste_contours(drawing):
    """Extract one closed outline per independent, solid paste aperture."""
    if drawing.has_regions or drawing.centerlines or any(not dark for dark, _ in drawing.flashes):
        raise ValueError('Paste Gerber must use solid aperture flashes without strokes or regions')
    if not drawing.flashes:
        raise ValueError('Paste Gerber has no apertures')
    outlines = []
    for _, polygons in drawing.flashes:
        # All supported flash types are convex. A rounded rectangle is plotted
        # as several overlapping primitives, so trace their combined perimeter.
        points = sorted({(round(x,6), round(y,6)) for polygon in polygons for x,y in polygon})

        def half_hull(vertices):
            hull = []
            for x,y in vertices:
                while len(hull) >= 2:
                    ax,ay = hull[-2]
                    bx,by = hull[-1]
                    if (bx-ax)*(y-by) - (by-ay)*(x-bx) > 1e-12:
                        break
                    hull.pop()
                hull.append((x,y))
            return hull

        outline = half_hull(points)[:-1] + half_hull(reversed(points))[:-1]
        if len(outline) < 3:
            raise ValueError('Paste Gerber contains a degenerate aperture')
        outlines.append(outline)

    # Convex overlapping or touching apertures would need a polygon union.
    # Reject those cases instead of producing intersecting cuts in the film.
    bounded = []
    for path in outlines:
        x,y = zip(*path)
        bounded.append((min(x), max(x), min(y), max(y), path))
    bounded.sort(key=lambda item: item[0])
    for i, (_, right, bottom, top, path) in enumerate(bounded):
        for other_left, _, other_bottom, other_top, other in bounded[i+1:]:
            if other_left > right:
                break
            if other_bottom <= top and bottom <= other_top and not separated(path, other):
                raise ValueError('Paste apertures overlap or touch')
    return outlines


def separated(first, second):
    # Disjoint convex polygons separate along a normal to at least one edge.
    for polygon in (first, second):
        for (ax,ay),(bx,by) in zip(polygon, polygon[1:]+polygon[:1]):
            dx,dy = bx-ax, by-ay
            a = [dx*y-dy*x for x,y in first]
            b = [dx*y-dy*x for x,y in second]
            if max(a) < min(b)-1e-12 or max(b) < min(a)-1e-12:
                return True
    return False


def closed_contours(drawing):
    if drawing.has_non_strokes:
        raise ValueError('The cut profile must contain stroke centerlines only')
    segments = [[(round(x,6),round(y,6)) for x,y in path] for path in drawing.centerlines]
    paths = []
    while segments:
        path = segments.pop()
        while path[0] != path[-1]:
            for index, other in enumerate(segments):
                if path[-1] == other[0]:
                    path.extend(other[1:])
                    break
                if path[-1] == other[-1]:
                    path.extend(other[-2::-1])
                    break
            else:
                raise ValueError('Cut profile has an open contour')
            segments.pop(index)
        paths.append(path[:-1])
    if not paths or any(len(p) < 3 for p in paths):
        raise ValueError('Cut profile needs a closed outline')
    return paths

