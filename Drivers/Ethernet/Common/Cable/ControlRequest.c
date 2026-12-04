
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
Wired_ControlTimed( struct devUnit *unit, U8 type, U8 request, U16 value, U16 index, U8 *data, U16 length, U32 *actual, U32 timeout )
{
	struct USB2_SetupData *setup;
	struct USB2_IORequest *ioreq;

	U8 shorts;
	S32 error;

	ioreq = unit->unit_USBControlIOReq;
	setup = unit->unit_USBRegister->Res_Control->SetupData;
	setup->RequestType = type;
	setup->RequestCode = request;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );
	ioreq->io_Command = ( type & REQTYPE_Read ) ? CMD_READ : CMD_WRITE;
	ioreq->io_Length = length;
	ioreq->io_Data = data;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( *setup );
	ioreq->io_TimeOut = timeout;
	shorts = ioreq->io_AllowShortPackets;

	if ( actual )
	{
		*actual = 0;
		ioreq->io_AllowShortPackets = TRUE;
	}

	IExec->DoIO( (PTR) ioreq );

	ioreq->io_Data = NULL;
	ioreq->io_AllowShortPackets = shorts;
	error = ioreq->io_Error;

	if ( ! error )
	{
		if ( ( ioreq->io_Actual > length ) || ( ( ! actual ) && ( ioreq->io_Actual != length ) ) )
		{
			error = IOERR_BADLENGTH;
		}
		else if ( actual )
		{
			*actual = ioreq->io_Actual;
		}
	}

	return ( error );
}

// --

S32
Wired_ControlRequest( struct devUnit *unit, U8 type, U8 request, U16 value, U16 index, U8 *data, U16 length )
{
	return ( Wired_ControlTimed( unit, type, request, value, index, data, length, NULL, 1000000U ) );
}

// --

S32
Wired_ControlRead( struct devUnit *unit, U8 request, U16 value, U16 index, U8 *data, U16 length, U32 *actual )
{
	return ( Wired_ControlTimed( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		request, value, index, data, length, actual, 1000000U ) );
}

// --
