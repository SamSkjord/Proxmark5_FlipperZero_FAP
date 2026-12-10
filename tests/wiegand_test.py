#!/usr/bin/env python3
# Copyright (C) Proxmark3 contributors. See AUTHORS.md for details.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see <http://www.gnu.org/licenses/>.

"""Check Wiegand FC/CN extraction from credential blocks."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def h10301(fc, cn):
    """Pack a 26-bit H10301 value with sentinel into 8 big-endian bytes."""
    w = (fc & 0xFF) << 17 | (cn & 0xFFFF) << 1  # parity bits left 0
    v = (1 << 26) | w
    return v.to_bytes(8, "big")


ROOT = Path(__file__).resolve().parent.parent

CASES = f'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wiegand.h"

int main(void) {{
    // H10301 FC=123 CN=4567
    const uint8_t b1[8] = {{ {", ".join(f"0x{b:02X}" for b in h10301(123, 4567))} }};
    WiegandCard c = wiegand_from_block(b1);
    assert(strcmp(c.format, "H10301") == 0 && c.known && c.bits == 26);
    assert(c.fc == 123 && c.cn == 4567);

    // H10301 FC=255 CN=65535 (field maxima)
    const uint8_t b2[8] = {{ {", ".join(f"0x{b:02X}" for b in h10301(255, 65535))} }};
    c = wiegand_from_block(b2);
    assert(c.fc == 255 && c.cn == 65535);

    // All-zero block: nothing to decode.
    const uint8_t z[8] = {{0}};
    c = wiegand_from_block(z);
    assert(!c.known && c.bits == 0);

    puts("Wiegand: H10301 FC/CN extracted correctly");
    return 0;
}}
'''

with tempfile.TemporaryDirectory(prefix="wiegand-") as folder:
    source = Path(folder) / "test.c"
    executable = Path(folder) / "test"
    source.write_text(CASES)
    command = shlex.split(os.environ.get("CC", "cc")) + [
        "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-I", str(ROOT / "readers"),
        str(source), str(ROOT / "readers/wiegand.c"), "-o", str(executable),
    ]
    subprocess.run(command, check=True)
    subprocess.run([str(executable)], check=True)
