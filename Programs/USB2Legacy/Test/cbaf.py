# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the wired Wireless USB connection context exchange."""
import os
from pathlib import Path
import subprocess
import tempfile


source = (Path(__file__).resolve().parents[1] / "src/CableAssociation.c").read_text()
protocol = source[source.index("#define CBAF_GET_INFO"):]

host = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define REQTYPE_Read 0x80
#define REQTYPE_Write 0
#define REQTYPE_Class 0x20
#define REQTYPE_Interface 1
#define LEGACY_LIMIT 65535U

struct USB2_Register {};
struct LegacyTarget { struct { unsigned IFC_Num; } Interface; };

static unsigned step, badLength, duplicate;
static U8 context[48];

static S32 Legacy_Number(const char *text, U32 max, U32 *value)
{
    char *end;
    unsigned long parsed = strtoul(text, &end, 0);
    if (!*text || *end || parsed > max)
        return FALSE;
    *value = parsed;
    return TRUE;
}

static S32 Legacy_Control(struct USB2_Register *reg, U8 type, U8 request, U16 value,
                          U16 interface, U8 *data, U16 length)
{
    assert(reg && interface == 3);
    switch (++step) {
    case 1: {
        const U8 info[] = {25, 0, 2, 0, 0,
                           7, 0, 1, 0, 0, 0, 0, 0, 0, 0,
                           4, 0, 1, 0, 1, 0, 128, 0, 0, 0};
        assert(type == 0xa1 && request == 1 && !value && length >= sizeof(info));
        memcpy(data, info, sizeof(info));
        if (duplicate)
            data[15] = 7;
        return sizeof(info);
    }
    case 2:
        assert(type == 0x21 && request == 3 && value == 0x0701 && length == 47);
        assert(!memcmp(data, (const U8[]){0,0,2,0,1,0, 1,0,2,0,0,0, 0,0x10,16,0}, 16));
        assert(!memcmp(data + 16, context, 16));
        assert(!memcmp(data + 32, (const U8[]){8,0,2,0,9,4, 12,0,5,0}, 10));
        assert(!memcmp(data + 42, "Amiga", 5));
        return length;
    case 3: {
        const U8 reply[44] = {2,0,4,0,44,0,0,0, 1,0x10,16,0,
                             0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
                             4,0x10,2,0,3,0, 8,0,2,0,9,4, 11,0,0,0};
        assert(type == 0xa1 && request == 2 && value == 0x0400 && length == 128);
        memcpy(data, reply, sizeof(reply));
        if (badLength)
            data[4]--;
        return sizeof(reply);
    }
    case 4:
        assert(type == 0x21 && request == 3 && value == 0x0401 && length == 78);
        assert(!memcmp(data, (const U8[]){0,0,2,0,1,0, 1,0,2,0,1,0,
                                        2,0,4,0,78,0,0,0, 2,0x10,48,0}, 24));
        assert(!memcmp(data + 24, context, 48));
        assert(!memcmp(data + 72, (const U8[]){4,0x10,2,0,6,0}, 6));
        return length;
    default: assert(0);
    }
    return -1;
}
"""

checks = r"""
int main(void)
{
    struct USB2_Register reg;
    struct LegacyTarget target = { .Interface.IFC_Num = 3 };
    char *args[] = { "associate", "context.bin", "6" };
    FILE *file = fopen(args[1], "wb");

    assert(file);
    memset(context, 0x45, 16);
    memset(context + 16, 0x19, 16);
    memset(context + 32, 0x72, 16);
    assert(fwrite(context, 1, sizeof(context), file) == sizeof(context) && !fclose(file));
    assert(Legacy_CBAF(&reg, &target, 3, args) && step == 4);

    step = 0;
    badLength = 1;
    assert(!Legacy_CBAF(&reg, &target, 3, args) && step == 3);
    badLength = 0;
    step = 0;
    args[2] = "4";
    assert(!Legacy_CBAF(&reg, &target, 3, args) && step == 3);

    step = 0;
    duplicate = 1;
    assert(!Legacy_CBAF(&reg, &target, 3, args) && step == 1);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    unit = directory / "cbaf.c"
    binary = directory / "cbaf"
    unit.write_text("\n".join([host, protocol, checks]))
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         str(unit), "-o", str(binary)], check=True,
    )
    subprocess.run([str(binary)], cwd=directory, check=True)
    print("CBAF host information, connection context and band mismatch checks passed.")
