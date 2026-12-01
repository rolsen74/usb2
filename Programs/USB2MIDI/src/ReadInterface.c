
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"

// --

BOOL
MIDI_ReadInterface( struct USB2_EPResource *resource, U32 number, U8 request, U16 value, U8 *data, U16 length )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;

	if ( ( ! resource ) || ( ! resource->SetupData ) || ( ! resource->IORequests ) || ( ! resource->IORequests[0] ) )
	{
		return ( FALSE );
	}

	io = resource->IORequests[0];
	setup = resource->SetupData;
	setup->RequestType = REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface;
	setup->RequestCode = request;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( number );
	setup->Length = LE_SWAP16( length );
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = 2000000;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	return ( ( ! error ) && ( io->io_Actual == length ) );
}

// --
