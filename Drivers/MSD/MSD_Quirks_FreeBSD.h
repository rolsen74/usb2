/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 1998 The NetBSD Foundation, Inc. All rights reserved.
 * Copyright (c) 1998 Lennart Augustsson. All rights reserved.
 * Copyright (c) 2008 Hans Petter Selasky. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

// Upstream snapshots (SHA-256):
// freebsd_quirk.c: c02f66237a23cc6ce764b68e6b3cb66f02c2935b18c21db628d0f8e83584c603
// freebsd_usbdevs: 9a001ec4a307e86521e6716e00a4e341b0af0ae7e1597000d823c943fe1c3fee

	{ 0x0411, 0x001c, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x04b4, 0x6830, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x04b8, 0x0602, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x04cf, 0x8818, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x04da, 0x0d01, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x04e6, 0x0003, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x054c, 0x0025, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x054c, 0x002d, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x058f, 0x9361, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x05e3, 0x0700, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x05e3, 0x0701, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x05e3, 0x0702, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0781, 0x0200, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x0781, 0x7100, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0781, 0x7104, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0781, 0x7112, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0781, 0x7113, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0781, 0xb6ba, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07b4, 0x0102, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07b4, 0x0105, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07b4, 0x0118, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07b4, 0x012c, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07b4, 0x012e, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07c4, 0x0400, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07c4, 0xa400, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x07cc, 0x0330, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x07f7, 0x011e, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x08ec, 0x0010, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE | MSD_QUIRK_SINGLE_LUN },
	{ 0x094f, 0x05fc, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0a16, 0x9988, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0c0b, 0xa109, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x0d7d, 0x1300, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0d7d, 0x1400, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0d7d, 0x1420, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x0dd8, 0x0003, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x1058, 0x0200, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x1058, 0x0400, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x12d1, 0x1f01, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x14cd, 0x6600, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x152d, 0x0567, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x152d, 0x3569, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x154b, 0x0010, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x18a5, 0x0243, 0x0000, 0xffff, MSD_QUIRK_READ_RESIDUE },
	{ 0x19d2, 0x1420, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x22b8, 0x4810, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
	{ 0x55aa, 0xa103, 0x0000, 0xffff, MSD_QUIRK_SINGLE_LUN },
