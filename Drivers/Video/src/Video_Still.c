
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define STILL_PROBE 0x0300
#define STILL_COMMIT 0x0400
#define STILL_TIMEOUT 100000U

// --

static U8
StillPattern( struct VideoUnit *unit )
{
	const U8 *desc;
	U32 remaining;
	U32 length;
	U32 index;
	U32 formats;
	S32 selected;
	S32 method;

	desc = (PTR) unit->StartMsg->ConfigDescriptors;
	remaining = Video_LE16( desc + 2 );
	selected = FALSE;
	method = FALSE;
	formats = 0;

	while( remaining >= 2 )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == unit->InterfaceNr ) && ( ! desc[3] );
			method = FALSE;
			formats = 0;
		}
		else if ( ( selected ) && ( length >= 3 ) && ( desc[1] == 0x24 ) )
		{
			if ( ( desc[2] == 1 ) && ( length >= 13 ) )
			{
				method = desc[9] == 2;
			}
			else if ( ( length >= 4 ) && ( ( desc[2] == 4 ) || ( desc[2] == 6 ) || ( desc[2] == 0x10 ) ) )
			{
				formats = desc[3];
			}
			else if ( ( method ) && ( formats == unit->FormatIndex ) && ( desc[2] == 3 ) && ( length >= 10 ) )
			{
				index = 5U + 4U * desc[4];

				if ( ( index >= length ) || ( ! desc[index] ) || ( desc[index] != length - index - 1 ) )
				{
					return ( 0 );
				}

				for ( index = 0; index < desc[4]; index++ )
				{
					if ( ( Video_LE16( desc + 5 + 4 * index ) == unit->Format.Width ) &&
						( Video_LE16( desc + 7 + 4 * index ) == unit->Format.Height ) )
					{
						return ( index + 1 );
					}
				}
			}
		}

		desc += length;
		remaining -= length;
	}

	return ( 0 );
}

// --

SEC_CODE S8
Video_Still_Prepare( struct VideoUnit *unit )
{
	U8 probe[11];
	U8 pattern;
	U8 index;
	S32 result;

	if ( ( unit->Stream ) || ( unit->ReadActive ) )
	{
		return ( IOERR_UNITBUSY );
	}

	if ( ( ! unit->StreamConfigured ) || ( unit->OV534 ) || ( unit->Format.Format == VIDEO_FORMAT_H264 ) )
	{
		return ( IOERR_NOCMD );
	}

	pattern = StillPattern( unit );

	if ( ! pattern )
	{
		return ( IOERR_NOCMD );
	}

	for ( index = 0; index < sizeof( probe ); index++ )
	{
		probe[index] = 0;
	}

	probe[0] = unit->FormatIndex;
	probe[1] = pattern;
	probe[2] = 1;
	unit->StillPrepared = FALSE;

	result = ( Video_Control_Index( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		1, STILL_PROBE, unit->InterfaceNr, probe, sizeof( probe ), STILL_TIMEOUT ) ) &&
		( Video_Control_Index( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x81, STILL_PROBE, unit->InterfaceNr, probe, sizeof( probe ), STILL_TIMEOUT ) );

	if ( ( result ) && ( probe[0] == unit->FormatIndex ) && ( probe[1] == pattern ) && ( probe[2] == 1 ) &&
		( Video_LE32( probe + 3 ) ) && ( Video_LE32( probe + 3 ) <= unit->Format.MaxFrameSize ) &&
		( Video_LE32( probe + 7 ) >= 2 ) && ( Video_LE32( probe + 7 ) == unit->PayloadSize ) )
	{
		unit->StillPrepared = Video_Control_Index( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
			1, STILL_COMMIT, unit->InterfaceNr, probe, sizeof( probe ), STILL_TIMEOUT );
	}

	unit->Control->IORequests[0]->io_Data = NULL;

	return ( unit->StillPrepared ? 0 : IOERR_NOCMD );
}

// --

SEC_CODE S32
Video_Still_Ready( struct VideoUnit *unit )
{
	return ( ( unit->StillPrepared ) && ( unit->Stream ) && ( unit->ReadActive ) &&
		( unit->CaptureStats.DeliveredFrames ) && ( ! unit->FrameDiscard ) );
}

// --
