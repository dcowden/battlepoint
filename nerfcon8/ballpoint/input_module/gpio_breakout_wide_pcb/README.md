# ATtiny1624 Qwiic breakout with wider traces

Each board is **34.1 × 24.2 mm**. Four fit on a **2.775 × 2.000 in** blank (70.485 × 50.80 mm) with **0.80 mm gaps**, **0.7425 mm side margins**, and **0.80 mm top and bottom margins**.

![Top view of the wider-trace breakout](board-top.png)

- [KiCad project](ATtiny1624_Qwiic_Wide.kicad_pro)
- [Single-board Gerbers](ATtiny1624_Qwiic_Wide_Gerbers.zip)
- [Four-board LightBurn job](ATtiny1624_Qwiic_Wide_4up.lbrn2)
- [Pinout and programming contacts](../gpio_breakout_compact_pcb/README.md#programming-contacts)
- [LightBurn pass sequence](../../../../control_squares/kicad/LIGHTBURN.md)

Typical traces are **0.85 mm**, up from 0.75 mm in the first wide-trace revision. Roughly **73%** of routed length is **0.80 mm** or wider, the widest rails are **0.95 mm**, and the tightest runs are **0.64 mm**. KiCad enforces **0.36 mm minimum copper clearance**, about twice the reported **0.007 in** laser kerf. The numbers are dimensions in the PCB artwork. Finished copper depends on focus, paint removal, and etching.

The SOIC, 1206 passives, Qwiic connector, and solder-direct pads retain their positions and solder-mask and paste openings. The board uses top copper only, with no holes. KiCad ERC and PCB DRC with schematic parity report zero violations and zero unconnected items.

The LightBurn job contains `HOLDER`, `FrontIsolate`, `FrontMask`, `EdgeCuts`, and `PasteApertures`. It opens with only `HOLDER` enabled. The stencil has 112 cutouts aligned to the board panel. Enable one output at a time. Set film speed and power before enabling the stencil.

To regenerate from the repository root, use the saved compact project as the template for the shop settings.

```powershell
$p = 'nerfcon8/ballpoint/input_module/gpio_breakout_wide_pcb'
$template = 'nerfcon8/ballpoint/input_module/gpio_breakout_compact_pcb/ATtiny1624_Qwiic_4up.lbrn2'
python control_squares/kicad/gen_lightburn.py "$p/ATtiny1624_Qwiic_Wide_Gerbers.zip" "$p/My_Wide_4up.lbrn2" `
  --template $template --blank 70.485 50.8 --offset 0.7425 0.8 --panel 2 2 --gap 0.8 --include-stencil
```
