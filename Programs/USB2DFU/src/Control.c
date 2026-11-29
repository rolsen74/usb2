
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"

// --

S32
DFU_Control( struct DFUTarget *target, BOOL read, U8 request, U16 value, U8 *data, U16 size, BOOL shortOK )
{
	struct USB2_EPResource *control;
	struct USB2_SetupData *setup;
	struct USB2_IORequest *io;

	S32 error;

	control = target->Reg->Res_Control;
	setup = control->SetupData;
	io = control->IORequests[0];
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = request;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( target->Interface.IFC_Num );
	setup->Length = LE_SWAP16( size );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = size;
	io->io_AllowShortPackets = shortOK;
	io->io_TimeOut = 5000000U;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( ( error ) || ( io->io_Actual > size ) || ( ( ! shortOK ) && ( io->io_Actual != size ) ) )
	{
		FPrintf( ErrorOutput(), "DFU request %lu failed (%ld, %lu/%lu bytes).\n",
			(U32) request, error, io->io_Actual, (U32) size );

		return ( -1 );
	}

	return ( io->io_Actual );
}

// --

BOOL
DFU_Ready( struct DFUTarget *target )
{
	U8 state;

	if ( DFU_Control( target, TRUE, DFU_GETSTATE, 0, & state, 1, FALSE ) < 0 )
	{
		return ( FALSE );
	}

	if ( state == DFU_ERROR )
	{
		if ( ( DFU_Control( target, FALSE, DFU_CLRSTATUS, 0, NULL, 0, FALSE ) < 0 ) ||
			( DFU_Control( target, TRUE, DFU_GETSTATE, 0, & state, 1, FALSE ) < 0 ) )
		{
			return ( FALSE );
		}
	}

	if ( state != DFU_IDLE )
	{
		FPrintf( ErrorOutput(), "Device is in DFU state %lu. Re-enter DFU mode before retrying.\n", (U32) state );

		return ( FALSE );
	}

	return ( TRUE );
}

// --
