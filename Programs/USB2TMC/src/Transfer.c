
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

static U8
TMC_NextTag( struct TMCDevice *device )
{
	device->Tag++;

	if ( ! device->Tag )
	{
		device->Tag = 1;
	}

	return ( device->Tag );
}

// --

static S32
TMC_Bulk( struct USB2_EPResource *endpoint, BOOL read, U32 size )
{
	struct USB2_IORequest *io;

	S32 error;

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		FPrintf( ErrorOutput(), "USBTMC transfer interrupted.\n" );

		return ( -1 );
	}

	io = endpoint->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = endpoint->Buffers[0];
	io->io_Length = size;
	io->io_TimeOut = TMC_TIMEOUT;
	io->io_AllowShortPackets = read;

	error = DoIO( (PTR) io );

	if ( ( error ) || ( io->io_Actual > size ) || ( ( ! read ) && ( io->io_Actual != size ) ) )
	{
		FPrintf( ErrorOutput(), "USBTMC bulk %s failed (%ld, %lu/%lu bytes).\n",
			read ? "IN" : "OUT", error, io->io_Actual, size );

		return ( -1 );
	}

	return ( io->io_Actual );
}

// --

BOOL
TMC_Write( struct TMCDevice *device, const char *command, U32 length )
{
	U8 *buffer;
	U32 padded;
	U8 tag;

	buffer = device->Out->Buffers[0];
	padded = ( length + 3 ) & ~3U;

	if ( ( ! length ) || ( length > TMC_BUFFER - TMC_HEADER ) )
	{
		return ( FALSE );
	}

	tag = TMC_NextTag( device );

	TMC_Header( buffer, TMC_MSG_OUT, tag, length, TMC_EOM );

	memcpy( buffer + TMC_HEADER, command, length );

	memset( buffer + TMC_HEADER + length, 0, padded - length );

	return ( TMC_Bulk( device->Out, FALSE, TMC_HEADER + padded ) >= 0 );
}

// --

BOOL
TMC_Read( struct TMCDevice *device, BPTR output )
{
	U8 *buffer;
	U32 remaining;
	U32 wanted;
	U32 length;
	S32 actual;
	U8 tag;

	remaining = TMC_RESPONSE_MAX;
	buffer = device->In->Buffers[0];

	while( remaining )
	{
		wanted = ( remaining < TMC_READ_SIZE ) ? remaining : TMC_READ_SIZE;

		tag = TMC_NextTag( device );

		TMC_Header( device->Out->Buffers[0], TMC_MSG_IN, tag, wanted, 0 );

		if ( TMC_Bulk( device->Out, FALSE, TMC_HEADER ) < 0 )
		{
			return ( FALSE );
		}

		actual = TMC_Bulk( device->In, TRUE, TMC_BUFFER );

		if ( actual < 0 )
		{
			return ( FALSE );
		}

		if ( ! TMC_CheckReply( buffer, actual, tag, wanted, & length ) )
		{
			FPrintf( ErrorOutput(), "Invalid USBTMC response.\n" );

			return ( FALSE );
		}

		if ( ( length ) && ( Write( output, buffer + TMC_HEADER, length ) != (S32) length ) )
		{
			FPrintf( ErrorOutput(), "Could not write the instrument response.\n" );

			return ( FALSE );
		}

		if ( buffer[8] & TMC_EOM )
		{
			return ( TRUE );
		}

		remaining -= length;
	}

	FPrintf( ErrorOutput(), "USBTMC response exceeded %lu bytes.\n", TMC_RESPONSE_MAX );

	return ( FALSE );
}

// --
