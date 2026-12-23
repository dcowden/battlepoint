# PCB ablation jobs for LightBurn

`gen_lightburn.py` replaces the artwork conversion and manual alignment steps in `genboards.bat`. It uses the Python standard library and copies the layer settings from `tile_square_board_switch_plus_compass.lbrn2` by default. It does not invoke KiCad, ImageMagick, or LightBurn. If you change the PCB, plot fresh Gerbers once in KiCad.

Open the generated `.lbrn2` as a **project** in LightBurn. Importing it as artwork does not bring over the cut settings. [LightBurn file management](https://docs.lightburnsoftware.com/latest/Reference/FileManagement/)

## Process on a fixed fixture

Set **Start From → Absolute Coords** for the job. If needed, select all geometry and move it together to the desired bed location before cutting the holder. Leave the project position and the cardboard fixture fixed between passes. Relative modes can re-anchor when the enabled output changes from the holder rectangle to the smaller board outlines. [LightBurn coordinates and job origin](https://docs.lightburnsoftware.com/2.0/Reference/CoordinatesOrigin/)

Enable **one Output layer at a time**. The job opens with only `HOLDER` enabled.

| Pass | Used for | Copied Ruida setting |
| --- | --- | --- |
| HOLDER | Cut the pocket in the cardboard | 40 mm/s, 60% max |
| FrontIsolate | With painted stock seated copper-side up, remove resist between traces and along the cut lines | 300 mm/s, 40% max, 200 DPI |
| FrontMask | After etching, return the stock to the same pocket and orientation. Use this pass to open the solder pads in the remaining or reapplied coating | 300 mm/s, 40% max, 200 DPI |
| EdgeCuts | Cut the four finished outlines after the pad-opening pass | 40 mm/s, 40% max, with the template's kerf setting |

The source bitmaps are 1200 DPI by default. The laser's scan interval stays at the value saved in the template. The mask pass opens solder-mask Gerber features, including the Qwiic connector's two anchor lands. The isolation pass reserves a 0.30 mm copper-removal band on each side of each cut centerline. Use your established material-specific settings for cutting the board stock.

## Generate another job

From the repository root in PowerShell:

~~~powershell
$p = 'nerfcon8/ballpoint/input_module/gpio_breakout_compact_pcb'
python control_squares/kicad/gen_lightburn.py "$p/ATtiny1624_Qwiic_Compact_Gerbers.zip" "$p/My_4up.lbrn2" `
  --blank 73.152 50.8 --offset 0.976 0.8 --panel 2 2 --gap 0.8
~~~

Use `--blank W H` for measured stock dimensions in millimeters. `--offset X Y` is measured right and down from the upper-left corner in the front view. `--side back` reads the back copper and mask and reflects the complete board placement horizontally about the blank's center. Generate a separate front and back job for a double-sided process, using the same holder location and flipping the blank horizontally. The compact breakout only needs the front job.

Supply a ZIP or directory with the KiCad Gerbers on a common origin, using Protel extensions. The front needs `.gtl`, `.gts`, and `.gm1` and the back needs `.gbl`, `.gbs`, and `.gm1`. For a nonstandard profile filename, pass `--profile NAME`. The profile must have a closed outside contour and may include enclosed cutout contours. Drill files, open profiles, and unsupported Gerber constructs are outside this generator's input. Existing output files are preserved. Pick a new name to regenerate.

The included project was opened in LightBurn Pro 2.0.05. It displayed the stock as 2.8800 × 2.0000 inches, the four outlines, both images in copper-side orientation, and only the holder enabled. No physical laser pass was run.

## Solder-paste stencil

Use `--include-stencil` to add the `PasteApertures` vector layer to the same job as the holder, masks, and edge cuts. The compact four-board project already includes it on C04. The generator reads `F.Paste` (`.gtp`) or, with `--side back`, `B.Paste` (`.gbp`) and uses the same panel placement as the masks.

~~~powershell
$p = 'nerfcon8/ballpoint/input_module/gpio_breakout_compact_pcb'
python control_squares/kicad/gen_lightburn.py "$p/ATtiny1624_Qwiic_Compact_Gerbers.zip" "$p/My_4up_With_Stencil.lbrn2" `
  --include-stencil --blank 73.152 50.8 --offset 0.976 0.8 --panel 2 2 --gap 0.8
~~~

For the stencil pass, replace the PCB stock with film and turn off Output for the holder, isolation, mask, and edge-cut layers. Hide the bitmap layers so you can see the apertures, turn on Show for `PasteApertures`, then enable Output for that layer after setting the film parameters. Keep the project in Absolute Coords if using the same registered fixture.

The compact panel has 28 openings per board and 112 in all. The direct-solder wire pads have no paste apertures. Leave extra Dura-Lar around the panel for a tape hinge. If the boards are already separated, hold them flat at the original 0.80 mm spacing and line the film up over the pads before taping. For a stencil-only project with alignment guides on tool layer T1, use `--stencil` in place of `--include-stencil`. For one board at a time, omit `--panel 2 2`.

`PasteApertures` starts with output disabled, zero power and zero kerf compensation. Test speed and power in Line mode on a single offcut of the same film before enabling it. The generator accepts independent solid Gerber aperture flashes, including KiCad's rounded rectangles. It rejects overlapping or touching apertures, polarity clears and drawn regions. [Grafix guidance on laser-cut stencils](https://www.grafixarts.com/plastic-film-questions/)

