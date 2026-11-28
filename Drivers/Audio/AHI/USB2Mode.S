/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "USB2ModeTags.h"

#define AHI_DRIVER "usb2"
#define AHI_MODE_NAME "USB2 : 16-bit stereo playback"

	.section .rodata
	.ascii "FORM"
	.long form_end - form
form:
	.ascii "AHIM"
	.ascii "AUDN"
	.long driver_end - driver
driver:
	.asciz AHI_DRIVER
driver_end:
	.balign 2
	.ascii "AUDM"
	.long mode_end - mode
mode:
	.long 0x80000064, USB2_AHI_MODE_ID	/* AHIDB_AudioID */
	.long 0x80000067, 1			/* AHIDB_Volume */
	.long 0x80000068, 1			/* AHIDB_Panning */
	.long 0x80000069, 1			/* AHIDB_Stereo */
	.long 0x8000806d, mode_name - mode	/* AHIDB_Name */
	.long 0, 0				/* TAG_END */
mode_name:
	.asciz AHI_MODE_NAME
mode_end:
	.balign 2
	.ascii "AUDM"
	.long capture_end - capture
capture:
	.long 0x80000064, USB2_AHI_MODE_ID + 1	/* AHIDB_AudioID */
	.long 0x8000806d, capture_name - capture	/* AHIDB_Name */
	.long USB2_AHI_CAPTURE_MODE_TAG, 1
	.long 0, 0
capture_name:
	.asciz "USB2 : 16-bit stereo recording"
capture_end:
	.balign 2
	.ascii "AUDM"
	.long hifi_end - hifi
hifi:
	.long 0x80000064, USB2_AHI_MODE_ID + 2	/* AHIDB_AudioID */
	.long 0x80000067, 1			/* AHIDB_Volume */
	.long 0x80000068, 1			/* AHIDB_Panning */
	.long 0x80000069, 1			/* AHIDB_Stereo */
	.long 0x8000006a, 1			/* AHIDB_HiFi */
	.long 0x8000806d, hifi_name - hifi	/* AHIDB_Name */
	.long USB2_AHI_HIFI24_MODE_TAG, 1
	.long 0, 0
hifi_name:
	.asciz "USB2 : 24-bit HiFi stereo playback"
hifi_end:
	.balign 2
	.ascii "AUDM"
	.long hifi32_end - hifi32
hifi32:
	.long 0x80000064, USB2_AHI_MODE_ID + 4	/* AHIDB_AudioID */
	.long 0x80000067, 1			/* AHIDB_Volume */
	.long 0x80000068, 1			/* AHIDB_Panning */
	.long 0x80000069, 1			/* AHIDB_Stereo */
	.long 0x8000006a, 1			/* AHIDB_HiFi */
	.long 0x8000806d, hifi32_name - hifi32	/* AHIDB_Name */
	.long USB2_AHI_HIFI32_MODE_TAG, 1
	.long 0, 0
hifi32_name:
	.asciz "USB2 : 32-bit HiFi stereo playback"
hifi32_end:
	.balign 2
	.ascii "AUDM"
	.long pcm8_end - pcm8
pcm8:
	.long 0x80000064, USB2_AHI_MODE_ID + 3	/* AHIDB_AudioID */
	.long 0x80000067, 1			/* AHIDB_Volume */
	.long 0x80000068, 1			/* AHIDB_Panning */
	.long 0x80000069, 1			/* AHIDB_Stereo */
	.long 0x8000806d, pcm8_name - pcm8	/* AHIDB_Name */
	.long USB2_AHI_PCM8_MODE_TAG, 1
	.long 0, 0
pcm8_name:
	.asciz "USB2 :  8-bit stereo playback"
pcm8_end:
	.balign 2
form_end:
