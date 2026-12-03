/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Serial_ControlTransfer( struct SerialUnit *unit, U8 type, U8 code, U16 value, U16 index,
	PTR data, U16 length, BOOL allow_short )
{
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *setup;

	ioreq = unit->Control->IORequests[0];
	setup = unit->Control->SetupData;

	setup->RequestType = type;
	setup->RequestCode = code;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );

	ioreq->io_Command = ( type & REQTYPE_Read ) ? CMD_READ : CMD_WRITE;
	ioreq->io_Data = data;
	ioreq->io_Length = length;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( struct USB2_SetupData );
	ioreq->io_AllowShortPackets = ( type & REQTYPE_Read ) != 0;

	DoIO( (PTR) ioreq );

	if ( ( ioreq->io_Error != USB2Err_NoError ) || ( ioreq->io_Actual > length ) ||
		( ( ! allow_short ) && ( ioreq->io_Actual != length ) ) )
	{
		DebugPrintF( "USB2 serial: control type $%02lX request $%02lX value $%04lX index $%04lX, error %ld, %lu/%lu bytes\n",
			(U32) type, (U32) code, (U32) value, (U32) index, (S32) ioreq->io_Error, ioreq->io_Actual, (U32) length );

		return ( -1 );
	}

	return ( ioreq->io_Actual );
}

// --

SEC_CODE S32
Serial_Control( struct SerialContext *ctx UNUSED, struct SerialUnit *unit, U8 type, U8 code, U16 value, U16 index,
	PTR data, U16 length )
{
	return ( Serial_ControlTransfer( unit, type, code, value, index, data, length, FALSE ) >= 0 );
}

// --
