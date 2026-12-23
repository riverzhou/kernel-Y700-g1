#!/usr/bin/env python3
"""Generate the Y700 camera register tables from parsed stock module JSON.

Inputs are produced locally with:
  python work/qti-chromatix-parser/chromatix_parser.py \
      work/com.qti.sensormodule.qtech_s5k4h7.bin \
      --json work/s5k4h7-module.json
  python .../chromatix_parser.py \
      work/com.qti.sensormodule.TXD_ov13b10.bin \
      --json work/ov13b10-module.json

Usage: python scripts/gen-y700-camera-tables.py <out.h>
"""

import json
import pathlib
import sys


def emit(prefix: str, name: str, regs: list[dict], skip_zero: bool) -> list[str]:
    lines = [f"static const struct y700_reg {prefix}_{name}[] = {{"]
    for reg in regs:
        if skip_zero and reg["addr"] == 0:
            # Two template entries at register 0x0000 exist in the stock
            # qtech module.  Their semantics are not understood; do not
            # write them until that has been verified.
            continue
        lines.append(f"\t{{ 0x{reg['addr']:04x}, 0x{reg['val']:02x} }},")
    lines.extend(["};", ""])
    return lines


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else root / "work/camera/y700-camera-regs.h"

    lines = [
        "/* SPDX-License-Identifier: GPL-2.0 */",
        "/*",
        " * Register tables generated from the stock TB-9707F camera modules:",
        " *   qtech_s5k4h7.bin and TXD_ov13b10.bin (ZUI 15.0.418, vendor.img).",
        " * Only verified register writes (16-bit address, 8-bit data) are kept.",
        " * The two address-zero entries in the S5K4H7 template are not emitted.",
        " * Do not edit by hand; regenerate with scripts/gen-y700-camera-tables.py.",
        " */",
        "#ifndef __Y700_CAMERA_REGS_H",
        "#define __Y700_CAMERA_REGS_H",
        "",
        "struct y700_reg {",
        "\tu16 addr;",
        "\tu8 val;",
        "};",
        "",
    ]

    for filename, prefix, skip_zero in (
        ("work/s5k4h7-module.json", "s5k4h7", True),
        ("work/ov13b10-module.json", "ov13b10", False),
    ):
        module = json.loads((root / filename).read_text())
        lines += emit(prefix, "init", module["init_settings"], skip_zero)
        if len(sys.argv) > 2 and sys.argv[2] == "all":
            modes = module["modes"]
        else:
            modes = [module["modes"][0]]
        for mode in modes:
            lines += emit(prefix, f"mode{mode['index']}", mode["reg_settings"], skip_zero)

    lines.append("#endif /* __Y700_CAMERA_REGS_H */")
    out.write_text("\n".join(lines) + "\n")
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
