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

"""Check ISO 14443-A SAK/ATQA typing against known cards."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent

# atqa, sak, has_ats, expected type. Values are the real selects of common
# cards; expected strings must match readers/hf14a_type.c exactly.
CASES = r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "hf14a_type.h"

struct Case { uint16_t atqa; uint8_t sak; bool ats; const char* want; };

int main(void) {
    const struct Case cases[] = {
        {0x0004, 0x08, false, "MIFARE Classic 1K"},
        {0x0044, 0x08, false, "MIFARE Classic 1K (7B)"},
        {0x0002, 0x18, false, "MIFARE Classic 4K"},
        {0x0042, 0x18, false, "MIFARE Classic 4K (7B)"},
        {0x0004, 0x09, false, "MIFARE Mini 0.3K"},
        {0x0004, 0x19, false, "MIFARE Classic 2K"},
        {0x0044, 0x00, false, "MIFARE Ultralight / NTAG"},
        {0x0044, 0x00, true,  "ISO 14443-4"},
        {0x0344, 0x20, true,  "MIFARE DESFire / Plus SL3"},
        {0x0004, 0x10, false, "MIFARE Plus 2K SL2"},
        {0x0004, 0x11, false, "MIFARE Plus 4K SL2"},
        {0x0004, 0x28, false, "SmartMX + Classic 1K"},
        {0x0004, 0x38, false, "SmartMX + Classic 4K"},
        {0x0004, 0x01, false, "TNP3xxx"},
        {0x0004, 0x18, true,  "MIFARE Plus/Classic 4K"},
        {0x0004, 0x08, true,  "MIFARE Plus/Classic 1K"},
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const struct Case* c = &cases[i];
        const char* got = hf14a_card_type(c->atqa, c->sak, c->ats);
        if(strcmp(got, c->want) != 0) {
            printf("case %zu atqa=%04X sak=%02X ats=%d: got \"%s\" want \"%s\"\n",
                   i, c->atqa, c->sak, c->ats, got, c->want);
            return 1;
        }
    }
    puts("HF 14a typing: all known cards named correctly");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="hf14a-type-") as folder:
    source = Path(folder) / "test.c"
    executable = Path(folder) / "test"
    source.write_text(CASES)
    command = shlex.split(os.environ.get("CC", "cc")) + [
        "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-I", str(ROOT / "readers"),
        str(source), str(ROOT / "readers/hf14a_type.c"), "-o", str(executable),
    ]
    subprocess.run(command, check=True)
    subprocess.run([str(executable)], check=True)
