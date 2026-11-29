
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bridge.h"

// --

static void
ReceiveByte( struct CamdCable *cable, U8 byte )
{
	MidiMsg message;
	U8 length;

	if ( byte >= 0xf8 )
	{
		if ( Camd_MessageLength( byte ) )
		{
			message.mm_Msg = (U32) byte << 24;

			ICamd->PutMidi( cable->Link, message.mm_Msg );
		}

		return;
	}

	if ( ( byte == 0xf7 ) && ( cable->SysExUsed ) )
	{
		cable->SysEx[cable->SysExUsed] = byte;
		cable->SysExUsed = 0;

		ICamd->PutSysEx( cable->Link, cable->SysEx );

		return;
	}

	if ( byte & 0x80 )
	{
		cable->SysExUsed = 0;
		cable->Used = 0;

		if ( byte == 0xf0 )
		{
			if ( ! cable->SysEx )
			{
				cable->SysEx = AllocVecTags( CAMD_SYSEX_MAX, TAG_END );
			}

			if ( cable->SysEx )
			{
				cable->SysEx[0] = byte;
				cable->SysExUsed = 1;
			}

			return;
		}

		length = Camd_MessageLength( byte );

		if ( length == 1 )
		{
			message.mm_Msg = (U32) byte << 24;

			ICamd->PutMidi( cable->Link, message.mm_Msg );
		}
		else if ( length )
		{
			cable->Message[0] = byte;
			cable->Used = 1;
		}

		return;
	}

	if ( cable->SysExUsed )
	{
		if ( cable->SysExUsed < CAMD_SYSEX_MAX - 1 )
		{
			cable->SysEx[cable->SysExUsed++] = byte;
		}
		else
		{
			cable->SysExUsed = 0;
		}

		return;
	}

	if ( ! cable->Used )
	{
		return;
	}

	cable->Message[cable->Used++] = byte;

	length = Camd_MessageLength( cable->Message[0] );

	if ( cable->Used == length )
	{
		message.mm_Msg = 0;
		message.mm_Status = cable->Message[0];
		message.mm_Data1 = cable->Message[1];
		message.mm_Data2 = ( length == 3 ) ? cable->Message[2] : 0;
		cable->Used = ( message.mm_Status < 0xf0 ) ? 1 : 0;

		ICamd->PutMidi( cable->Link, message.mm_Msg );
	}
}

// --

void
Camd_Receive( struct CamdCable *cable, const U8 *data, U32 size )
{
	U32 index;

	// Also accept devices using CIN 0xf to send individual MIDI bytes.
	for( index = 0; index < size; index++ )
	{
		ReceiveByte( cable, data[index] );
	}
}

// --
