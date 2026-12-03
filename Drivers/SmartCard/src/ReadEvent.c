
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
ReadEvent( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance, uint64_t *cursor,
	struct USB2SmartCardEvent *event )
{
	struct SmartCardDriver *base;
	struct SmartCardReader *reader;

	uint64_t distance;
	LONG result;

	if ( ( unit >= USB2SMARTCARD_UNITS ) || ( ! instance ) || ( ! cursor ) )
	{
		return ( USB2SC_BadArgument );
	}

	base = (PTR) Self->Data.LibBase;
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
					IExec->CopyMem( &reader->EventHistory[*cursor % CCID_EVENT_HISTORY], event, sizeof( *event ) );

					( *cursor )++;

					if ( ! event->Slots )
					{
						result = USB2SC_EventOverflow;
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
	return ( ReadEvent( Self, unit, instance, cursor, NULL ) );
}

// --

LONG
SmartCard_ReadEvent( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance,
	uint64_t *cursor, struct USB2SmartCardEvent *event )
{
	if ( ! event )
	{
		return ( USB2SC_BadArgument );
	}

	return ( ReadEvent( Self, unit, instance, cursor, event ) );
}

// --
