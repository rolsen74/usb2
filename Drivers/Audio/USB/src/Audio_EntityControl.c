
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE U32
Audio_EntityControl( struct AudioUnit *unit, U8 interface, U8 entity,
	U16 selector, U8 request, U32 read, U8 *buffer, U16 length )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *setup;

	U8 allowShort;

	control = unit->Register->Res_Control;
	ioreq = control->IORequests[0];
	setup = control->SetupData;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = request;
	setup->Value = LE_SWAP16( selector );
	setup->Index = LE_SWAP16( ( (U16) entity << 8 ) | interface );
	setup->Length = LE_SWAP16( length );
	ioreq->io_Command = read ? CMD_READ : CMD_WRITE;
	ioreq->io_Data = buffer;
	ioreq->io_Length = length;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( *setup );
	allowShort = ioreq->io_AllowShortPackets;
	ioreq->io_AllowShortPackets = read;

	DoIO( (PTR) ioreq );

	ioreq->io_AllowShortPackets = allowShort;
	ioreq->io_Data = NULL;

	if ( ioreq->io_Error )
	{
		AUDIO_TRACE( "entity %lu interface %lu request %lu failed, USB error %ld\n",
			(U32) entity, (U32) interface, (U32) request, (S32) ioreq->io_Error );

		if ( ioreq->io_Error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( control );
		}

		return ( 0 );
	}

	return ( ioreq->io_Actual );
}

// --
