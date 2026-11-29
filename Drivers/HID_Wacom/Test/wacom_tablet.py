# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the QEMU PenPartner interrupt report decoder."""

import os
from pathlib import Path
import subprocess
import tempfile

DRIVER = Path(__file__).resolve().parent.parent

PREAMBLE = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

typedef uint8_t U8;
typedef int8_t S8;
typedef uint32_t U32;
typedef int32_t S32;
typedef uint64_t U64;
#define FALSE 0
#define TRUE 1

struct WacomSample {
    U32 X, Y, Pressure;
    U8 Buttons;
};
"""

CASES = r"""
int main(void)
{
    struct WacomSample sample = {0};
    U8 report[] = {2, 0x58, 0x13, 0xc4, 0x0e, 0, 0x81};

    assert(Wacom_Data(report, 7, &sample));
    assert(sample.X == 4952 && sample.Y == 3780);
    assert(sample.Buttons == 0 && sample.Pressure == 0);

    report[6] = 0;
    assert(Wacom_Data(report, 7, &sample));
    assert(sample.Buttons == 1 && sample.Pressure == 0x3fffffff);

    report[5] = 0x40;
    report[6] = 0x81;
    assert(Wacom_Data(report, 7, &sample));
    assert(sample.Buttons == 2 && sample.Pressure == 0);

    report[5] = 0x20;
    report[6] = 0;
    assert(Wacom_Data(report, 7, &sample));
    assert(sample.Buttons == 4);

    report[5] = 0;
    report[1] = report[2] = 0xff;
    report[6] = 0x7f;
    assert(Wacom_Data(report, 7, &sample));
    assert(sample.Buttons == 1 && sample.X == 5040 && sample.Pressure == 0x7fffffff);

    assert(!Wacom_Data(report, 6, &sample));
    report[0] = 1;
    assert(!Wacom_Data(report, 7, &sample));
    assert(sample.Buttons == 1);

    report[0] = 2;
    report[6] = 0x81;
    assert(Wacom_Data(report, 7, &sample));
    assert(sample.Buttons == 0);

    puts("Wacom PenPartner position, pressure, switches and report validation passed.");
    return 0;
}
"""


def main():
    constants = "\n".join(
        line for line in (DRIVER / "inc/Wacom.h").read_text().splitlines()
        if line.startswith(("#define WACOM_REPORT_", "#define WACOM_MAX_"))
    )
    decoder = "\n".join(
        line for line in (DRIVER / "src/Wacom_Data.c").read_text().splitlines()
        if not line.startswith("#include")
    )
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory)
        program = path / "tablet"
        code = path / "tablet.c"
        code.write_text("\n".join((PREAMBLE, constants, decoder, CASES)))
        subprocess.run(
            [os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra",
             "-Werror", str(code), "-o", str(program)],
            check=True,
        )
        subprocess.run([str(program)], check=True)


if __name__ == "__main__":
    main()
