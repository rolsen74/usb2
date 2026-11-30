
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define AMP_INFO_OPCODE 0x1409
#define AMP_INFO_EVENT_SIZE 36

// --

static S32
ReadInfo( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number )
{
	struct USB2_IORequest *io;

	U8 command[3];
	U8 event[257];
	U32 idx;
	S32 error;

	command[0] = AMP_INFO_OPCODE & 0xff;
	command[1] = AMP_INFO_OPCODE >> 8;
	command[2] = 0;

	if ( Legacy_Control( reg, REQTYPE_Class | REQTYPE_Interface, 0x2b, 0, number,
		command, sizeof( command ) ) != sizeof( command ) )
	{
		return ( FALSE );
	}

	io = events->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Length = sizeof( event );
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = LEGACY_TIMEOUT;

	for ( idx = 0; idx < 4; idx++ )
	{
		io->io_Data = event;

		error = DoIO( (PTR) io );

		io->io_Data = NULL;

		if ( ( error ) || ( io->io_Actual < 2 ) || ( io->io_Actual != (U32) event[1] + 2 ) )
		{
			return ( FALSE );
		}

		if ( ( io->io_Actual < 6 ) || ( event[0] != 0x0e ) ||
			( event[3] != command[0] ) || ( event[4] != command[1] ) )
		{
			continue;
		}

		if ( ( event[5] ) || ( io->io_Actual != AMP_INFO_EVENT_SIZE ) )
		{
			fprintf( stderr, "Read Local AMP Info failed (HCI status 0x%02X).\n", (unsigned) event[5] );

			return ( FALSE );
		}

		printf( "AMP status 0x%02X, controller type 0x%02X, PAL capabilities 0x%02X%02X\n",
			(unsigned) event[6], (unsigned) event[23], (unsigned) event[25], (unsigned) event[24] );

		return ( TRUE );
	}

	return ( FALSE );
}

// --

S32
Legacy_AMP( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct USB2_EPResource *events;

	U32 number;
	S32 result;

	number = target->Interface.IFC_Num;

	events = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EndPointNr, target->InterruptIn, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, TAG_END );

	if ( ! events )
	{
		return ( FALSE );
	}

	result = ReadInfo( reg, events, number );

	USB2_EPRes_Release( events );

	return ( result );
}

// --
