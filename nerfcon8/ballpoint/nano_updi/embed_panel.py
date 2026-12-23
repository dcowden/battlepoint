"""Build and embed the ATtiny1624 panel firmware and validated EEPROM presets."""

import json
import os
import subprocess
import sys
from pathlib import Path

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
module = project.parent / "input_module"
sys.path.insert(0, str(module))
from provision import make_image

output = Path(env.subst("$BUILD_DIR"))
output.mkdir(parents=True, exist_ok=True)
target_build = output / "panel_build"
target_env = os.environ.copy()
target_env["PLATFORMIO_BUILD_DIR"] = str(target_build)
target_env["PYTHONDONTWRITEBYTECODE"] = "1"
subprocess.run([sys.executable, "-m", "platformio", "run", "-d", str(module), "-e", "attiny1624"],
               env=target_env, check=True)

objcopy = Path(env.PioPlatform().get_package_dir("toolchain-atmelavr")) / "bin" / "avr-objcopy"
binary = output / "panel.bin"
subprocess.run([str(objcopy), "-I", "ihex", "-O", "binary", "--gap-fill", "0xff",
                str(target_build / "attiny1624" / "firmware.hex"), str(binary)], check=True)
firmware = binary.read_bytes()
if not 0 < len(firmware) <= 16384:
    raise ValueError("ATtiny1624 image must fit in its 16 KiB flash")


def byte_array(data):
    return ",\n".join("    " + ", ".join(f"0x{value:02X}" for value in data[i:i + 16])
                     for i in range(0, len(data), 16))


# Keep the shipped menu numbers stable when new profiles are added.
menu_order = ("bcd_pair", "pot", "single_panel", "team_switch", "two_toggles", "pot_team")
menu_position = {name: position for position, name in enumerate(menu_order)}
profile_paths = (module / "profiles" / "attiny1624").glob("*.json")
presets = []
for path in sorted(profile_paths, key=lambda path: (menu_position.get(path.stem, len(menu_order)), path.stem)):
    profile = json.loads(path.read_text(encoding="utf-8"))
    if profile.get("mcu") != "attiny1624":
        raise ValueError(f"{path.name} must target the ATtiny1624")
    presets.append((path.stem, make_image(profile, 1, 0x30)))
if not presets:
    raise ValueError("No ATtiny1624 presets")

content = [
    "#pragma once",
    "#include <avr/pgmspace.h>",
    f"const uint8_t panelFirmware[] PROGMEM = {{\n{byte_array(firmware)}\n}};",
    f"struct Preset {{ char name[{max(len(name) for name, _ in presets) + 1}]; "
    f"uint8_t image[{len(presets[0][1])}]; }};",
    "const Preset presets[] PROGMEM = {",
]
for name, image in presets:
    content.append(f'    {{"{name}", {{\n{byte_array(image)}\n    }}}},')
content.append("};\n")
header = output / "panel_image.h"
encoded = "\n".join(content).encode("ascii")
if not header.exists() or header.read_bytes() != encoded:
    header.write_bytes(encoded)
env.Append(CPPPATH=[str(output)])
