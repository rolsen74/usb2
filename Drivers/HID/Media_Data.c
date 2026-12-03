
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"
#include <libraries/keymap.h>

// --

static const U16 MediaUsages[] = { 0xb7, 0xcd, 0xb6, 0xb5, 0xb9, 0xbc, 0xe2, 0xe9, 0xea };

// --

SEC_CODE static void
UpdateMedia( struct USBBase *usbbase, struct HID_ReportNode *rn, U16 media )
{
	U32 index;
	U16 raw;
	U16 changed;
	U16 mask;
	U8 down;

	changed = rn->Media ^ media;

	if ( ! changed )
	{
		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for( index = 0; index < 6; index++ )
	{
		mask = 1U << index;

		if ( changed & mask )
		{
			raw = RAWKEY_MEDIA_STOP + index;
			down = ( media & mask ) != 0;

			if ( HID_Hold_Input( usbbase, raw, 0, down ) )
			{
				Input_Raw_Key( usbbase, rn, raw | ( down ? 0 : IECODE_UP_PREFIX ), usbbase->usb_HID_Qualifiers );
			}
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	rn->Media = media;

	if ( ( changed & media ) >> 6 )
	{
		HID_Media_Volume( usbbase, ( changed & media ) >> 6 );
	}
}

// --

SEC_CODE void
HID_Media_Data( struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq )
{
	struct HID_ReportLayout *layout;
	struct HID_BitNode *bn;
	struct HIDData *hd;

	const U8 *data;
	U32 id;
	U32 report;
	U32 index;
	U32 usage;
	U32 key;
	S32 raw;
	S64 value;
	U16 media;

	hd = rn->HIDData;
	data = ioreq->req_Public.io_Data;
	id = hd->NumberedInput ? data[0] : 0;
	layout = hd->Layouts[id];
	media = 0;

	if ( ! layout->HasMedia )
	{
		return;
	}

	for( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		if ( bn->ReportID != id )
		{
			continue;
		}

		for( index = 0; index < bn->BitCount; index++ )
		{
			raw = Report_Read_Value( usbbase, ioreq, bn, index, bn->MinLogical < 0 );
			value = ( bn->MinLogical < 0 ) ? (S64) raw : (S64) (U32) raw;

			if ( ( value < bn->MinLogical ) || ( value > bn->MaxLogical ) )
			{
				continue;
			}

			if ( bn->Flags & 2 )
			{
				if ( ! value )
				{
					continue;
				}

				usage = Report_Get_Usage( bn, index, TRUE );
			}
			else
			{
				usage = Report_Get_Usage( bn, value - bn->MinLogical, FALSE );
			}

			if ( ( usage == 0x000c0238 ) && ( ( bn->Flags & 6 ) == 6 ) )
			{
				Input_Mouse_Scroll( usbbase, rn, MIN( value, INT32_MAX ), TRUE );

				continue;
			}

			for( key = 0; key < sizeof( MediaUsages ) / sizeof( MediaUsages[0] ); key++ )
			{
				if ( usage == ( 0x000c0000U | MediaUsages[key] ) )
				{
					media |= 1U << key;
				}
			}
		}
	}

	hd->Layouts[id]->Media = media;

	for( report = 0; report < 256; report++ )
	{
		layout = hd->Layouts[report];

		if ( ( layout ) && ( layout->Owner[HID_Report_Input] == rn ) )
		{
			media |= layout->Media;
		}
	}

	UpdateMedia( usbbase, rn, media );
}

// --

SEC_CODE void
HID_Media_Release( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	UpdateMedia( usbbase, rn, 0 );
}

// --
