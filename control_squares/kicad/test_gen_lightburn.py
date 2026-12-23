import base64
import re
import struct
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

import gen_lightburn as gen

ROOT = Path(__file__).resolve().parents[2]
TILES = ROOT / 'control_squares/kicad'
CARRIER = ROOT / 'nerfcon8/ballpoint/input_module/gpio_breakout_pcb'
COMPACT = CARRIER.with_name('gpio_breakout_compact_pcb')
TEMPLATE = TILES / 'tile_square_board_switch_plus_compass.lbrn2'
GERBERS = CARRIER / 'ATtiny1624_Qwiic_Breakout_Gerbers.zip'


class LightBurnTest(unittest.TestCase):
    def test_project_geometry_and_process(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'board.lbrn2'
            gen.build(GERBERS, TEMPLATE, output, blank=(63.5, 63.5))
            project = ET.parse(output).getroot()
            layers = project.findall('CutSetting') + project.findall('CutSetting_Img')
            by_priority = sorted(layers, key=lambda n: int(n.find('priority').get('Value')))
            self.assertEqual([n.find('name').get('Value') for n in by_priority],
                             ['HOLDER', 'FrontIsolate', 'FrontMask', 'EdgeCuts'])
            self.assertEqual([n.find('doOutput').get('Value') for n in by_priority],
                             ['1', '0', '0', '0'])
            self.assertEqual(by_priority[1].find('interval').get('Value'), '0.127')
            images = [s for s in project.findall('Shape') if s.get('Type') == 'Bitmap']
            self.assertEqual(len(images), 2)
            self.assertEqual(images[0].findtext('XForm'), images[1].findtext('XForm'))
            # The Ruida profile has both axes reversed. The drawing must still
            # appear in the same physical orientation as the copper-side CAD view.
            scales = list(map(float,images[0].findtext('XForm').split()))
            self.assertLess(scales[0],0)
            self.assertLess(scales[3],0)
            holder = next(s for s in project.findall('Shape') if s.get('CutIndex') == '0')
            self.assertEqual(float(holder.get('W')), 63.5)
            for raster in images:
                png = base64.b64decode(raster.get('Data'))
                self.assertEqual(png[:8], b'\x89PNG\r\n\x1a\n')
                self.assertEqual(struct.unpack('>II', png[16:24]), (3000, 3000))

    def test_polygon_isolation_and_mask_polarity(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'board.lbrn2'
            gen.build(GERBERS, TEMPLATE, output, blank=(63.5, 63.5))
            isolate, mask = [s for s in ET.parse(output).getroot().findall('Shape')
                             if s.get('Type') == 'Bitmap']
            # Normal top-left artwork coordinates converted to LightBurn's stored bottom-up PNG.
            self.assertEqual(sample(isolate, 9.35, 9), 255)  # PA4 pad preserves copper.
            self.assertEqual(sample(mask, 9.35, 9), 0)       # PA4 pad loses resist.
            self.assertEqual(sample(isolate, 2.35, 10.75), 255)  # Ground rail between pads.
            self.assertEqual(sample(mask, 2.35, 10.75), 255)     # Rail between pads stays covered.
            self.assertEqual(sample(isolate, 12, 29), 0)     # Unrouted board area.
            self.assertEqual(sample(isolate, 40, 9), 255)    # Excess stock stays covered.
            self.assertEqual(sample(isolate, 36.15, 15), 0)  # Copper-free edge cutting path.

    def test_too_small_blank_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaisesRegex(ValueError, 'fit'):
                gen.build(GERBERS, TEMPLATE, Path(temp) / 'board.lbrn2', blank=(34, 36))

    def test_horizontal_flip_uses_full_blank(self):
        profile = gen.Placement(63.5, 63.5, (0, 0), 'back')
        self.assertEqual(profile.from_front((0,0)), (63.5,0))
        self.assertEqual(profile.from_front((36,0)), (27.5,0))

    def test_panel_keeps_one_holder_and_four_cutlines(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'panel.lbrn2'
            gen.build(GERBERS, TEMPLATE, output, blank=(80,80), offset=(2,2),
                      panel=(2,2), gap=1, dpi=240)
            shapes = ET.parse(output).getroot().findall('Shape')
            self.assertEqual(sum(s.get('Type')=='Rect' for s in shapes),1)
            self.assertEqual(sum(s.get('Type')=='Bitmap' for s in shapes),2)
            self.assertEqual(sum(s.get('Type')=='Path' for s in shapes),4)
            with self.assertRaisesRegex(ValueError,'fit'):
                gen.build(GERBERS, TEMPLATE, Path(temp)/'too-small.lbrn2',
                          blank=(73.152,50.8), panel=(2,2), gap=1)

    def test_actual_compact_panel_pads_match_at_each_copy(self):
        job = ET.parse(COMPACT / 'ATtiny1624_Qwiic_4up.lbrn2').getroot()
        iso, mask = [s for s in job.findall('Shape') if s.get('Type')=='Bitmap']
        cuts = [s for s in job.findall('Shape') if s.get('CutIndex')=='1']
        self.assertEqual(len(cuts),4)
        for x in (.976,36.976):
            for y in (.8,25.8):
                self.assertEqual(sample(iso,x+9.35,y+3.65,(73.152,50.8)),255)
                self.assertEqual(sample(mask,x+9.35,y+3.65,(73.152,50.8)),0)
                self.assertEqual(sample(mask,x+2.35,y+4.9,(73.152,50.8)),255)

    def test_stencil_keeps_paste_openings_aligned_to_the_board_panel(self):
        blank = (73.152, 50.8)
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'stencil.lbrn2'
            gen.build_stencil(COMPACT / 'ATtiny1624_Qwiic_Compact_Gerbers.zip', TEMPLATE,
                              output, blank=blank, offset=(.976, .8), panel=(2, 2))
            project = ET.parse(output).getroot()
        cut, guides = project.findall('CutSetting')
        self.assertEqual((cut.get('type'), guides.get('type')), ('Cut', 'Tool'))
        self.assertEqual([layer.find('doOutput').get('Value') for layer in (cut, guides)], ['0', '0'])
        self.assertEqual(cut.find('maxPower').get('Value'), '0')
        shapes = project.findall('Shape')
        openings = [s for s in shapes if s.get('CutIndex') == cut.find('index').get('Value')]
        refs = [s for s in shapes if s.get('CutIndex') == guides.find('index').get('Value')]
        self.assertEqual(len(openings), 112)
        self.assertEqual(len(refs), 5)
        self.assertEqual({s.get('Type') for s in openings}, {'Path'})
        self.assertEqual(len(shapes), 117)
        bounds = set()
        for path in openings:
            coords = re.findall(r'V([^ ]+) ([^c]+)c', path.findtext('VertList'))
            self.assertTrue(path.findtext('PrimList').endswith(f'L{len(coords)-1} 0'))
            x, y = zip(*[(blank[0]-float(px), float(py)) for px, py in coords])
            bounds.add(tuple(round(v, 5) for v in (min(x), min(y), max(x), max(y))))
        for x in (.976, 36.976):
            for y in (.8, 25.8):
                # First pad of the ATtiny, measured from the front outline, is 1.95 × .60 mm.
                self.assertIn(tuple(round(v, 5) for v in (x+14.15, y+7.39, x+16.10, y+7.99)), bounds)

    def test_stencil_rejects_duplicate_apertures(self):
        drawing = gen.read_gerber('''%FSLAX46Y46*%%MOMM*%%ADD10R,1X1*%
            D10*X1000000Y1000000D03*X1000000Y1000000D03*M02*''', 'paste')
        with self.assertRaisesRegex(ValueError, 'overlap'):
            gen.paste_contours(drawing)

    def test_combined_job_adds_only_an_inactive_stencil_layer(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            source = COMPACT / 'ATtiny1624_Qwiic_Compact_Gerbers.zip'
            panel = dict(blank=(73.152, 50.8), offset=(.976, .8), panel=(2, 2))
            gen.build(source, TEMPLATE, temp/'pcb.lbrn2', dpi=240, stage='mask', **panel)
            gen.build(source, TEMPLATE, temp/'combined.lbrn2', dpi=240, stage='mask',
                      include_stencil=True, **panel)
            gen.build_stencil(source, TEMPLATE, temp/'stencil.lbrn2', **panel)
            pcb, combined, stencil = (ET.parse(temp/f'{name}.lbrn2').getroot()
                                      for name in ('pcb', 'combined', 'stencil'))

        cut = next(n for n in combined.findall('CutSetting') if n.find('name').get('Value')=='PasteApertures')
        index = cut.find('index').get('Value')
        self.assertEqual(cut.find('doOutput').get('Value'), '0')
        self.assertEqual(cut.find('hide').get('Value'), '1')
        self.assertEqual(cut.find('maxPower').get('Value'), '0')
        paste = [s for s in combined.findall('Shape') if s.get('CutIndex')==index]
        standalone = [s for s in stencil.findall('Shape') if s.get('CutIndex')=='0']
        self.assertEqual(len(paste), 112)
        self.assertEqual([s.findtext('VertList') for s in paste], [s.findtext('VertList') for s in standalone])
        for s in paste:
            combined.remove(s)
        combined.remove(cut)
        for tag in ('Shape','CutSetting','CutSetting_Img'):
            self.assertEqual([ET.tostring(x) for x in combined.findall(tag)],
                             [ET.tostring(x) for x in pcb.findall(tag)])

    def test_existing_front_job_can_supply_shop_settings(self):
        template = COMPACT / 'ATtiny1624_Qwiic_4up.lbrn2'
        original = ET.parse(template).getroot()
        edge = next(l for l in original.findall('CutSetting') if l.find('name').get('Value') == 'EdgeCuts')
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'panel.lbrn2'
            gen.build(GERBERS, template, output, blank=(70, 50), dpi=240, include_stencil=True)
            generated = ET.parse(output).getroot()
        actual = next(l for l in generated.findall('CutSetting') if l.find('name').get('Value') == 'EdgeCuts')
        fields = ('kerf', 'speed', 'minPower', 'maxPower')
        self.assertEqual({n.tag: n.get('Value') for n in actual if n.tag in fields},
                         {n.tag: n.get('Value') for n in edge if n.tag in fields})


def sample(shape, x, y, blank=(63.5,63.5)):
    from zlib import decompress
    data = base64.b64decode(shape.get('Data'))
    w,h = struct.unpack('>II', data[16:24])
    pos = 8
    chunks = []
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos+8])
        if kind == b'IDAT':
            chunks.append(data[pos+8:pos+8+length])
        pos += length + 12
    rows = decompress(b''.join(chunks))
    ix = int(x*w/blank[0])
    iy = h - 1 - int(y*h/blank[1])
    return rows[iy*(w+1)+ix+1]


if __name__ == '__main__':
    unittest.main()

