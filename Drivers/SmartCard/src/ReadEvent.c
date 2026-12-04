
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

// --

static LONG
ReadEvent( struct SmartCardDriver *base, ULONG unit, ULONG instance, uint64_t *cursor,
	struct USB2SmartCardEventRecord *event, BOOL typed )
{
	struct SmartCardReader *reader;

	uint64_t distance;
	LONG result;

	if ( ( unit >= USB2SMARTCARD_UNITS ) || ( ! instance ) || ( ! cursor ) )
	{
		return ( USB2SC_BadArgument );
	}

	result = USB2SC_NoReader;

	IExec->ObtainSemaphore( &base->Lock );

	reader = base->Readers[unit];

	if ( ( reader ) && ( reader->Instance == instance ) )
	{
		result = reader->EventResult;

		if ( ( result == USB2SC_Okay ) || ( ( event ) && ( *cursor < reader->EventNext ) ) )
		{
			result = USB2SC_Okay;

			if ( ! event )
			{
				*cursor = reader->EventNext;
			}
			else if ( *cursor > reader->EventNext )
			{
				result = USB2SC_BadArgument;
			}
			else
			{
				distance = reader->EventNext - *cursor;

				if ( ! distance )
				{
					result = USB2SC_NoEvent;
				}
				else if ( distance > reader->EventCount )
				{
					*cursor = reader->EventNext - reader->EventCount;
					result = USB2SC_EventOverflow;
				}
				else
				{
					do
					{
						IExec->CopyMem( &reader->EventHistory[*cursor % CCID_EVENT_HISTORY], event, sizeof( *event ) );
						( *cursor )++;
					}
					while ( ( ! typed ) && ( event->Type == USB2SC_HardwareError ) && ( *cursor < reader->EventNext ) );

					if ( ( ! typed ) && ( event->Type == USB2SC_EventGap ) )
					{
						result = USB2SC_EventOverflow;
					}
					else if ( ( ! typed ) && ( event->Type == USB2SC_HardwareError ) )
					{
						result = reader->EventResult == USB2SC_Okay ? USB2SC_NoEvent : reader->EventResult;
					}
				}
			}
		}
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( result );
}

// --

LONG
SmartCard_GetCursor( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance, uint64_t *cursor )
{
	return ( ReadEvent( (PTR) Self->Data.LibBase, unit, instance, cursor, NULL, FALSE ) );
}

// --

LONG
SmartCard_ReadEvent( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance,
	uint64_t *cursor, struct USB2SmartCardEvent *event )
{
	struct USB2SmartCardEventRecord record;

	LONG result;

	if ( ! event )
	{
		return ( USB2SC_BadArgument );
	}

	result = ReadEvent( (PTR) Self->Data.LibBase, unit, instance, cursor, &record, FALSE );

	if ( result == USB2SC_Okay )
	{
		IExec->CopyMem( &record.Change, event, sizeof( *event ) );
	}

	return ( result );
}

// --

LONG
SmartCard_ReadEventRecord( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
	uint64_t *cursor, struct USB2SmartCardEventRecord *event )
{
	if ( ! event )
	{
		return ( USB2SC_BadArgument );
	}

	return ( ReadEvent( (PTR) Self->Data.LibBase, unit, instance, cursor, event, TRUE ) );
}

// --
