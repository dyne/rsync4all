# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

import sys
from pathlib import Path


def font_array(name, path):
    data = path.read_bytes()
    rows = (", ".join(str(byte) for byte in data[i:i + 24]) for i in range(0, len(data), 24))
    return f"static const unsigned char {name}[] = {{\n    " + ",\n    ".join(rows) + "\n};\n"


regular, semibold, output = map(Path, sys.argv[1:])
output.write_text(font_array("inter_regular", regular) + font_array("inter_semibold", semibold),
                  encoding="ascii")
