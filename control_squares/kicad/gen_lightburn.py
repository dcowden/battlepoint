"""Generate a LightBurn PCB ablation or solder-paste stencil job from KiCad Gerbers."""

import argparse
from base64 import b64encode
from copy import deepcopy
from dataclasses import dataclass
from math import ceil, isfinite
from pathlib import Path, PurePosixPath
from struct import pack
import sys
import xml.etree.ElementTree as ET
from zipfile import BadZipFile, ZipFile
from zlib import compressobj, crc32

from laser_gerber import closed_contours, paste_contours, read_gerber, stroke

TEMPLATE = Path(__file__).with_name('tile_square_board_switch_plus_compass.lbrn2')
POSITIONS = ('holder', 'isolate', 'mask', 'edges')


@dataclass(frozen=True)
class Placement:
    blank_width: float
    blank_height: float
    offset: tuple
    side: str

    def from_front(self, point):
        x,y = point[0]+self.offset[0], point[1]+self.offset[1]
        return (self.blank_width-x if self.side == 'back' else x, y)


class Raster:
    """Grayscale raster with board-space dimensions and pixel-center sampling."""

    def __init__(self, placement, dpi, background):
        self.width_mm = placement.blank_width
        self.height_mm = placement.blank_height
        self.w = round(self.width_mm*dpi/25.4)
        self.h = round(self.height_mm*dpi/25.4)
        if min(self.w,self.h) < 1 or self.w*self.h > 36_000_000:
            raise ValueError('Raster dimensions are outside the supported range')
        self.rows = [bytearray([background])*self.w for _ in range(self.h)]

    def fill(self, contours, value):
        edges = []
        for contour in contours:
            points = [(x*self.w/self.width_mm, y*self.h/self.height_mm) for x,y in contour]
            for (x1,y1),(x2,y2) in zip(points,points[1:]+points[:1]):
                if y1 != y2:
                    if y1 > y2:
                        x1,y1,x2,y2 = x2,y2,x1,y1
                    edges.append((y1,y2,x1,(x2-x1)/(y2-y1)))
        if not edges:
            return
        first = max(0, ceil(min(e[0] for e in edges)-.5))
        last = min(self.h, ceil(max(e[1] for e in edges)-.5))
        # Only evaluate edges intersecting the active scanline. Copper planes can have
        # thousands of vertices and the clear area remains at exact stock coordinates.
        edges.sort()
        active = []
        i = 0
        for row_index in range(first,last):
            y = row_index+.5
            while i<len(edges) and edges[i][0]<=y:
                active.append(edges[i])
                i+=1
            active = [e for e in active if y<e[1]]
            xs = sorted(e[2]+(y-e[0])*e[3] for e in active)
            row = self.rows[row_index]
            for x1,x2 in zip(xs[::2],xs[1::2]):
                left,right = max(0,ceil(x1-.5)), min(self.w,ceil(x2-.5))
                if left<right:
                    row[left:right] = bytes([value])*(right-left)

    def png(self):
        def chunk(tag,data):
            return pack('>I',len(data))+tag+data+pack('>I',crc32(tag+data))
        compressor = compressobj(level=6)
        encoded = bytearray()
        # LightBurn embeds bitmaps with the bottom row first.
        for row in reversed(self.rows):
            encoded += compressor.compress(b'\x00'+row)
        encoded += compressor.flush()
        return (b'\x89PNG\r\n\x1a\n'
                + chunk(b'IHDR',pack('>IIBBBBB',self.w,self.h,8,0,0,0,0))
                + chunk(b'pHYs',pack('>IIB',3780,3780,1))
                + chunk(b'IDAT',bytes(encoded)) + chunk(b'IEND',b''))


def layer_files(source, side, profile, *, stencil=False, include_stencil=False):
    suffixes = {'copper': '.gtl' if side=='front' else '.gbl',
                'mask': '.gts' if side=='front' else '.gbs',
                'profile': '.gm1'}
    paste_suffix = '.gtp' if side=='front' else '.gbp'
    if stencil:
        suffixes = {'paste': paste_suffix, 'profile': '.gm1'}
    elif include_stencil:
        suffixes['paste'] = paste_suffix
    layers = {}
    def collect(entries, read):
        for kind,suffix in suffixes.items():
            requested = profile if kind=='profile' else None
            matches = [p for p in entries if (p.name.casefold()==requested.casefold()
                      if requested else p.suffix.lower()==suffix)]
            if len(matches)!=1:
                raise ValueError(f'Expected one {kind} Gerber ({requested or suffix}), found {len(matches)}')
            layers[kind] = read(matches[0]).decode('ascii')
    if source.is_dir():
        collect([p for p in source.iterdir() if p.is_file()],lambda p:p.read_bytes())
    else:
        with ZipFile(source) as archive:
            entries = [PurePosixPath(n) for n in archive.namelist() if not n.endswith('/')]
            collect(entries,lambda p:archive.read(p.as_posix()))
    return {kind: read_gerber(text,kind) for kind,text in layers.items()}


def template_settings(template):
    original = ET.parse(template).getroot()
    if original.tag != 'LightBurnProject' or original.get('FormatVersion') != '1':
        raise ValueError('The template must be an .lbrn2 LightBurn project')
    cuts = {}
    for child in original:
        name = child.find('name')
        if child.tag in ('CutSetting','CutSetting_Img') and name is not None:
            cuts[name.get('Value')] = deepcopy(child)
    for side in ('Back','Front'):
        names = ('HOLDER', f'{side}Isolate', f'{side}Mask', 'EdgeCuts')
        if all(name in cuts for name in names):
            selected = [cuts[name] for name in names]
            break
    else:
        raise ValueError('The template needs HOLDER, a matching Front or Back isolate and mask pair, and EdgeCuts')
    if [n.tag for n in selected] != ['CutSetting','CutSetting_Img','CutSetting_Img','CutSetting']:
        raise ValueError('Expected Line, Image, Image and Line layers')
    holder_index = selected[0].find('index').get('Value')
    holders = [(float(node.get('W')),float(node.get('H'))) for node in original.findall('Shape')
               if node.get('Type')=='Rect' and node.get('CutIndex')==holder_index]
    holder = tuple(round(n,3) for n in max(holders,key=lambda pair:pair[0]*pair[1])) if holders else None
    return original, selected, holder


def assign(node, key, value):
    target = node.find(key)
    if target is None:
        target = ET.SubElement(node,key)
    target.set('Value',str(value))


def num(value):
    return format(value,'.9g')


def place_shape(root, kind, index, transform, **attrs):
    node = ET.SubElement(root,'Shape',{'Type':kind,'CutIndex':index,**attrs})
    ET.SubElement(node,'XForm').text = ' '.join(map(num,transform))
    return node


def add_bitmap(root, layer_index, name, raster, mirror_x, mirror_y):
    # LightBurn uses the bitmap's 96 DPI baseline for W/H. Its affine transform
    # sets the exact physical width and height independent of source resolution.
    w, h = raster.w*25.4/96, raster.h*25.4/96
    sx = (-1 if mirror_x else 1)*raster.width_mm/w
    sy = (-1 if mirror_y else 1)*raster.height_mm/h
    place_shape(root,'Bitmap',layer_index,(sx,0,0,sy,raster.width_mm/2,raster.height_mm/2),
                W=num(w), H=num(h), File=name+'.png', SourceHash=layer_index,
                Gamma='1', Contrast='0', Brightness='0', Data=b64encode(raster.png()).decode('ascii'))


def add_path(root, index, points, blank, mirror_x, mirror_y):
    path = place_shape(root,'Path',index,(1,0,0,1,0,0))
    vertices = [(blank[0]-x if mirror_x else x, y if mirror_y else blank[1]-y) for x,y in points]
    ET.SubElement(path,'VertList').text = ''.join(f'V{num(x)} {num(y)}c0x1c1x1' for x,y in vertices)
    ET.SubElement(path,'PrimList').text = ''.join(f'L{i} {(i+1)%len(points)}' for i in range(len(points)))


def profile_area(paths):
    def area(points):
        return abs(sum(x1*y2-x2*y1 for (x1,y1),(x2,y2)
                       in zip(points,points[1:]+points[:1]))/2)
    exterior = max(paths,key=area)
    def inside(x,y,path):
        return sum((y1>y)!=(y2>y) and x < (x2-x1)*(y-y1)/(y2-y1)+x1
                   for (x1,y1),(x2,y2) in zip(path,path[1:]+path[:1]))%2==1
    if any(not all(inside(x,y,exterior) for x,y in path)
           for path in paths if path is not exterior):
        raise ValueError('Expected one exterior cut contour with optional enclosed cutouts')
    return list(zip(*exterior))


def panel_layout(profile, blank, offset, side, panel, gap):
    if not blank or any(not isfinite(n) or n<=0 for n in blank):
        raise ValueError('Specify the measured stock dimensions with --blank W H')
    if any(not isfinite(n) or n<0 for n in (*offset,gap)) or any(n<1 for n in panel):
        raise ValueError('Offsets and gap must be nonnegative and panel dimensions positive')
    if side not in ('front','back'):
        raise ValueError('Unknown board side')
    paths = closed_contours(profile)
    xs,ys = profile_area(paths)
    width,height = max(xs)-min(xs), max(ys)-min(ys)
    span = (panel[0]*width+(panel[0]-1)*gap, panel[1]*height+(panel[1]-1)*gap)
    if not width or not height or any(s+i > b+1e-6 for s,i,b in zip(span,offset,blank)):
        raise ValueError('The board panel and offset do not fit the stock')
    positions = [Placement(*blank,(offset[0]+col*(width+gap),offset[1]+row*(height+gap)),side)
                 for row in range(panel[1]) for col in range(panel[0])]
    return width,height,(min(xs), max(ys)),positions,paths


def stock_paths(rings, position, origin):
    min_x,max_y = origin
    return [[position.from_front((x-min_x,max_y-y)) for x,y in ring] for ring in rings]


def project_root(original):
    root = ET.Element('LightBurnProject', dict(original.attrib))
    # Preserve the template's device origin and compensate the artwork.
    mirrors = tuple(root.get(key,'').lower() in ('true','1') for key in ('MirrorX','MirrorY'))
    for key in ('VariableText','UIPrefs'):
        node = original.find(key)
        if node is not None:
            root.append(deepcopy(node))
    return root,mirrors


def write_project(root, output):
    ET.indent(root)
    # Exclusive creation preserves an existing job or template.
    with Path(output).open('xb') as file:
        ET.ElementTree(root).write(file,encoding='utf-8',xml_declaration=True)


def add_paste_layer(root, drawing, width, height, origin, positions, blank, mirrors, *, hidden):
    apertures = paste_contours(drawing)
    if any(not (0 < x-origin[0] < width and 0 < origin[1]-y < height)
           for path in apertures for x,y in path):
        raise ValueError('Paste aperture outside the board bounds. Check the Gerber origins')
    used = {layer.find('index').get('Value') for layer in root if layer.tag.startswith('CutSetting')}
    index = next((str(i) for i in range(30) if str(i) not in used), None)
    if index is None:
        raise ValueError('No unused LightBurn cut layer for the stencil')
    cut = ET.Element('CutSetting',type='Cut')
    for name,value in dict(index=index,name='PasteApertures',priority=len(used),hide=int(hidden),
                           doOutput=0,minPower=0,maxPower=0,minPower2=0,maxPower2=0,
                           kerf=0,numPasses=1).items():
        assign(cut,name,value)
    first_shape = next((i for i,node in enumerate(root) if node.tag=='Shape'),len(root))
    root.insert(first_shape,cut)
    for position in positions:
        for points in stock_paths(apertures,position,origin):
            add_path(root,index,points,blank,*mirrors)
    return len(apertures)*len(positions)


def build(source, template, output, *, blank=None, offset=(0,0), side='front',
          dpi=1200, cut_clearance=.30, profile=None, stage='holder', panel=(1,1), gap=.8,
          include_stencil=False):
    original, cuts, default_blank = template_settings(Path(template))
    blank = blank or default_blank
    if not isfinite(cut_clearance) or cut_clearance<0 or dpi<=0:
        raise ValueError('Cut clearance must be nonnegative and artwork DPI positive')
    if panel!=(1,1) and gap<cut_clearance:
        raise ValueError('Panel gap must be at least as large as cut clearance')
    if stage not in POSITIONS:
        raise ValueError('Unknown start pass')
    drawings = layer_files(Path(source),side,profile,include_stencil=include_stencil)
    width,height,origin,positions,paths = panel_layout(drawings['profile'],blank,offset,side,panel,gap)
    contours = []
    copper, isolate, pads = (Raster(positions[0],dpi,255) for _ in range(3))
    for position in positions:
        contours.extend(stock_paths(paths,position,origin))
        for drawing,raster in ((drawings['copper'],copper),(drawings['mask'],pads)):
            for dark,rings in drawing.areas:
                raster.fill(stock_paths(rings,position,origin),0 if dark else 255)
    isolate.fill(contours,0)
    # Keep both images on the same stock-sized frame. Outside the board region
    # the original resist stays in place, except for the deliberate cut clearance.
    found_copper = False
    for i in range(isolate.h):
        original_row = isolate.rows[i]
        copper_row = copper.rows[i]
        pads_row = pads.rows[i]
        pads.rows[i] = bytearray(p|r for p,r in zip(pads_row,original_row))
        isolate.rows[i] = bytearray(r|(255-c) for c,r in zip(copper_row,original_row))
        found_copper |= any(c==0 and r==0 for c,r in zip(copper_row,original_row))
    if not found_copper:
        raise ValueError('No copper inside the profile. Check the layer origins')
    if not any(0 in row for row in pads.rows):
        raise ValueError('No pad openings inside the profile. Check the layer origins')
    if cut_clearance:
        for path in contours:
            for area in stroke(path+[path[0]],2*cut_clearance):
                isolate.fill([area],0)

    root,(mirror_x,mirror_y) = project_root(original)
    indexes = {}
    labels = ('HOLDER',f'{side.title()}Isolate',f'{side.title()}Mask','EdgeCuts')
    for priority,(role,label,layer) in enumerate(zip(POSITIONS,labels,cuts)):
        indexes[role] = layer.find('index').get('Value')
        assign(layer,'name',label)
        assign(layer,'priority',priority)
        assign(layer,'doOutput',1 if stage==role else 0)
        assign(layer,'hide',0)
        root.append(layer)
    if len(set(indexes.values())) != 4:
        raise ValueError('Template layer indices must be distinct')
    place_shape(root,'Rect',indexes['holder'],(1,0,0,1,blank[0]/2,blank[1]/2),
                W=num(blank[0]),H=num(blank[1]),Cr='0')
    add_bitmap(root,indexes['isolate'],labels[1],isolate,mirror_x,mirror_y)
    add_bitmap(root,indexes['mask'],labels[2],pads,mirror_x,mirror_y)
    # Emit the exterior last so any holes are cut while the board is still attached.
    for points in sorted(contours,key=lambda a: (max(x for x,y in a)-min(x for x,y in a))*
                                                (max(y for x,y in a)-min(y for x,y in a))):
        add_path(root,indexes['edges'],points,blank,mirror_x,mirror_y)
    stencil_notes = ''
    if include_stencil:
        add_paste_layer(root,drawings['paste'],width,height,origin,positions,blank,
                        (mirror_x,mirror_y),hidden=True)
        stencil_notes = (' For the stencil, swap in the film and disable all PCB outputs. '
                         'Show PasteApertures and set film speed and power before enabling its output.')
    ET.SubElement(root,'Notes', {'ShowOnLoad':'0','Notes':
        'Use Absolute Coords and keep the fixture fixed. Enable one Output layer per operation. '
        'HOLDER, isolate, remove and etch, '
        'return to the same pocket for mask, then EdgeCuts. '
        f'{side.title()} copper view. Black bitmap pixels remove resist.' + stencil_notes})
    write_project(root,output)
    return width,height,blank


def build_stencil(source, template, output, *, blank=None, offset=(0,0), side='front',
                  profile=None, panel=(1,1), gap=.8):
    original, _, default_blank = template_settings(Path(template))
    blank = blank or default_blank
    drawings = layer_files(Path(source),side,profile,stencil=True)
    width,height,origin,positions,paths = panel_layout(drawings['profile'],blank,offset,side,panel,gap)
    root,mirrors = project_root(original)
    count = add_paste_layer(root,drawings['paste'],width,height,origin,positions,blank,mirrors,hidden=False)
    guide = ET.Element('CutSetting',type='Tool')
    for name,value in dict(index=30,name='PanelAlignment',priority=1,hide=0,doOutput=0).items():
        assign(guide,name,value)
    first_shape = next(i for i,node in enumerate(root) if node.tag=='Shape')
    root.insert(first_shape,guide)
    place_shape(root,'Rect','30',(1,0,0,1,blank[0]/2,blank[1]/2),W=num(blank[0]),H=num(blank[1]),Cr='0')
    for position in positions:
        for points in stock_paths(paths,position,origin):
            add_path(root,'30',points,blank,*mirrors)
    ET.SubElement(root,'Notes', {'ShowOnLoad':'0','Notes':
        f'{side.title()} solder paste. T1 shows panel and board outlines for alignment. '
        'Set speed and power for your stencil film before enabling PasteApertures.'})
    write_project(root,output)
    return width,height,blank,count


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('gerbers',type=Path,help='KiCad Gerber ZIP or directory (Protel extensions)')
    cli.add_argument('output',type=Path,help='New .lbrn2 file')
    cli.add_argument('--template',type=Path,default=TEMPLATE,help='Shop LightBurn project to copy settings from')
    cli.add_argument('--blank',nargs=2,type=float,metavar=('W','H'),help='Measured stock size in mm (default: template holder)')
    cli.add_argument('--offset',nargs=2,type=float,default=(0,0),metavar=('X','Y'),
                     help='Board offset from upper-left corner on the front view of the stock, in mm')
    cli.add_argument('--panel',nargs=2,type=int,default=(1,1),metavar=('COLS','ROWS'),
                     help='Replicate one board in a panel on the same blank')
    cli.add_argument('--gap',type=float,default=.8,help='Gap between board outlines in mm')
    cli.add_argument('--side',choices=('front','back'),default='front',help='Back mirrors horizontally in the full stock')
    cli.add_argument('--profile',help='Override the cut-profile Gerber file name within the ZIP/directory')
    cli.add_argument('--dpi',type=int,default=1200,help='Embedded artwork DPI, independent of the template scan interval')
    cli.add_argument('--cut-clearance',type=float,default=.30,help='Copper-removal band on each side of cut centerlines, in mm')
    cli.add_argument('--stage',choices=POSITIONS,default='holder',help='The only Output layer enabled when the file opens')
    stencil = cli.add_mutually_exclusive_group()
    stencil.add_argument('--stencil',action='store_true',help='Export a stencil-only project')
    stencil.add_argument('--include-stencil',action='store_true',help='Add a disabled stencil layer to the PCB job')
    args = cli.parse_args()
    if args.output.suffix.lower()!='.lbrn2':
        cli.error('Output must use .lbrn2')
    placement = dict(blank=args.blank,offset=args.offset,side=args.side,
                     profile=args.profile,panel=tuple(args.panel),gap=args.gap)
    try:
        if args.stencil:
            width,height,blank,count = build_stencil(args.gerbers,args.template,args.output,**placement)
            output_state = f'{count} paste cutouts. Laser output is disabled.'
        else:
            width,height,blank = build(args.gerbers,args.template,args.output,**placement,
                dpi=args.dpi,cut_clearance=args.cut_clearance,stage=args.stage,include_stencil=args.include_stencil)
            output_state = f'{args.stage} is the only enabled Output layer.'
    except (ValueError,OSError,ET.ParseError,BadZipFile) as error:
        cli.error(str(error))
    print(f'{args.output}: {args.panel[0]*args.panel[1]} board(s), {width:g} x {height:g} mm, '
          f'on {blank[0]:g} x {blank[1]:g} mm stock. '
          f'{output_state}')


if __name__ == '__main__':
    main()

