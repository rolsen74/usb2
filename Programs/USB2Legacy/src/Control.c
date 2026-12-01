
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

S32
Legacy_ControlTimeout( struct USB2_Register *reg, U8 type, U8 code, U16 value, U16 index,
	U8 *bytes, U16 length, U32 timeout )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 read;
	S32 error;

	resource = reg->Res_Control;

	if ( ( ! resource ) || ( ! resource->SetupData ) || ( ! resource->IORequests ) || ( ! resource->IORequests[0] ) )
	{
		return ( -1 );
	}

	io = resource->IORequests[0];
	setup = resource->SetupData;
	read = ( type & REQTYPE_Read ) != 0;
	setup->RequestType = type;
	setup->RequestCode = code;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = bytes;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_AllowShortPackets = read;
	io->io_TimeOut = timeout;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	if ( ( error ) || ( io->io_Actual > length ) || ( ( ! read ) && ( io->io_Actual != length ) ) )
	{
		return ( -1 );
	}

	return ( io->io_Actual );
}

// --

S32
Legacy_Control( struct USB2_Register *reg, U8 type, U8 code, U16 value, U16 index, U8 *bytes, U16 length )
{
	return ( Legacy_ControlTimeout( reg, type, code, value, index, bytes, length, LEGACY_TIMEOUT ) );
}

// --

void
Legacy_Unregister( struct USB2_Register *reg )
{
	struct Message *msg;

	while ( ( msg = GetMsg( reg->Stack_MsgPort ) ) )
	{
		ReplyMsg( msg );
	}

	USB2_Reg_Unregister( reg );
}

// --
