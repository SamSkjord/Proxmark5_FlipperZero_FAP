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

"""Check the bundled DES / 3DES against known-answer vectors."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent

TEST = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "des.h"

static int eq(const uint8_t* a, const uint8_t* b) { return memcmp(a, b, 8) == 0; }

int main(void) {
    // FIPS-81 single-DES known answer.
    const uint8_t key[8]  = {0x13, 0x34, 0x57, 0x79, 0x9B, 0xBC, 0xDF, 0xF1};
    const uint8_t pt[8]   = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    const uint8_t ct[8]   = {0x85, 0xE8, 0x13, 0x54, 0x0F, 0x0A, 0xB4, 0x05};
    uint8_t out[8];

    des_ecb(key, pt, out, false);
    assert(eq(out, ct) && "DES encrypt");
    des_ecb(key, ct, out, true);
    assert(eq(out, pt) && "DES decrypt");

    // 2-key 3DES with K1==K2 reduces to single DES.
    uint8_t key2[16];
    memcpy(key2, key, 8);
    memcpy(key2 + 8, key, 8);
    des3_2key_ecb(key2, pt, out, false);
    assert(eq(out, ct) && "3DES(K||K) encrypt == DES");
    des3_2key_ecb(key2, ct, out, true);
    assert(eq(out, pt) && "3DES(K||K) decrypt == DES");

    // 2-key 3DES round-trips with distinct halves.
    const uint8_t key3[16] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
        0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10};
    uint8_t enc[8];
    des3_2key_ecb(key3, pt, enc, false);
    des3_2key_ecb(key3, enc, out, true);
    assert(eq(out, pt) && "3DES round trip");

    puts("DES/3DES: FIPS vector and round trips pass");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="des-") as folder:
    source = Path(folder) / "test.c"
    executable = Path(folder) / "test"
    source.write_text(TEST)
    command = shlex.split(os.environ.get("CC", "cc")) + [
        "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-I", str(ROOT / "readers"),
        str(source), str(ROOT / "readers/des.c"), "-o", str(executable),
    ]
    subprocess.run(command, check=True)
    subprocess.run([str(executable)], check=True)
