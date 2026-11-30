
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

#define TMC488_MSG_TRIGGER 128

// --

S32
TMC_Bulk( struct USB2_EPResource *endpoint, BOOL read, U32 size, U32 timeout )
{
	struct USB2_IORequest *io;

	S32 error;

	io = endpoint->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = endpoint->Buffers[0];
	io->io_Length = size;
	io->io_TimeOut = timeout;
	io->io_AddZeroPackets = FALSE;
	io->io_AllowShortPackets = read;

	error = DoIO( (PTR) io );

	if ( ( error ) || ( io->io_Actual > size ) || ( ( ! read ) && ( io->io_Actual != size ) ) )
	{
		return ( error ? error : -1 );
	}

	return ( io->io_Actual );
}

// --

static BOOL
TMC_Send( struct TMCDevice *device, U32 size, U8 tag )
{
	S32 actual;

	actual = TMC_Bulk( device->Out, FALSE, size, TMC_TIMEOUT );

	if ( actual < 0 )
	{
		FPrintf( ErrorOutput(), "USBTMC Bulk-OUT failed (%ld).\n", actual );

		TMC_Recover( device, FALSE, tag, actual );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

BOOL
TMC488_Trigger( struct TMCDevice *device )
{
	U8 tag;

	if ( ! ( device->USB488InterfaceCaps & TMC488_CAN_TRIGGER ) )
	{
		FPrintf( ErrorOutput(), "The instrument does not advertise USB488 trigger support.\n" );

		return ( FALSE );
	}

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		return ( FALSE );
	}

	tag = TMC_NextTag( device );

	if ( ! tag )
	{
		return ( FALSE );
	}

	TMC_Header( device->Out->Buffers[0], TMC488_MSG_TRIGGER, tag, 0, 0 );

	return ( TMC_Send( device, TMC_HEADER, tag ) );
}

// --

BOOL
TMC_Write( struct TMCDevice *device, const char *command, U32 length )
{
	U8 *buffer;
	U32 padded;
	U8 tag;

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		FPrintf( ErrorOutput(), "USBTMC transfer interrupted.\n" );

		return ( FALSE );
	}

	if ( ( ! length ) || ( length > TMC_BUFFER - TMC_HEADER ) )
	{
		return ( FALSE );
	}

	buffer = device->Out->Buffers[0];
	padded = ( length + 3 ) & ~3U;

	tag = TMC_NextTag( device );

	if ( ! tag )
	{
		return ( FALSE );
	}

	TMC_Header( buffer, TMC_MSG_OUT, tag, length, TMC_EOM );

	memcpy( buffer + TMC_HEADER, command, length );

	memset( buffer + TMC_HEADER + length, 0, padded - length );

	return ( TMC_Send( device, TMC_HEADER + padded, tag ) );
}

// --

static S32
TMC_Receive( struct TMCDevice *device, U8 *buffer, U32 size, U32 *received )
{
	U64 deadline;
	U32 packet;
	U32 timeout;
	S32 actual;

	deadline = TMC_Now() + TMC_TIMEOUT;
	packet = device->In->EndPointMax;
	*received = 0;

	// USB2 may discard the byte count of a failed request. Keep completed packets.
	while( ( *received < size ) && ( timeout = TMC_TimeLeft( deadline ) ) )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			FPrintf( ErrorOutput(), "USBTMC transfer interrupted.\n" );

			return ( IOERR_ABORTED );
		}

		actual = TMC_Bulk( device->In, TRUE, packet, timeout );

		if ( actual < 0 )
		{
			return ( actual );
		}

		memcpy( buffer + *received, device->In->Buffers[0], actual );

		*received += actual;

		if ( (U32) actual < packet )
		{
			return ( 0 );
		}
	}

	return ( ( *received == size ) ? USB2Err_Host_Overflow : USB2Err_Host_Timeout );
}

// --

static BOOL
TMC_ReadReply( struct TMCDevice *device, U8 tag, U32 wanted, BPTR output, S32 termchar,
	U32 *length, U8 *attributes )
{
	U8 buffer[TMC_BUFFER];
	U32 packet;
	U32 readSize;
	U32 received;
	U32 available;
	U32 expected;
	S32 error;
	BOOL valid;
	BOOL complete;
	BOOL written;

	packet = device->In->EndPointMax;
	readSize = TMC_BUFFER - ( TMC_BUFFER % packet );
	*attributes = 0;
	*length = 0;

	error = TMC_Receive( device, buffer, readSize, &received );

	valid = TMC_CheckReply( buffer, received, tag, wanted, &expected, attributes );

	complete = FALSE;
	written = TRUE;

	if ( valid )
	{
		available = received - TMC_HEADER;
		*length = available < expected ? available : expected;
		complete = ( available >= expected ) && ( available - expected < packet );

		if ( ( *attributes & TMC_TERMCHAR ) && ( ( termchar == TMC_NO_TERMCHAR ) || ( ! expected ) ||
			( ( available >= expected ) && ( buffer[TMC_HEADER + expected - 1] != termchar ) ) ) )
		{
			valid = FALSE;
		}

		if ( ( valid ) && ( *length ) )
		{
			written = ( Write( output, buffer + TMC_HEADER, *length ) == (S32) *length );
		}
	}

	if ( ! written )
	{
		FPrintf( ErrorOutput(), "Could not write the instrument response.\n" );
	}

	if ( error )
	{
		FPrintf( ErrorOutput(), "USBTMC Bulk-IN failed (%ld, %lu bytes received).\n", error, received );

		TMC_Recover( device, TRUE, tag, error );

		return ( FALSE );
	}

	if ( ( ! valid ) || ( ! complete ) )
	{
		FPrintf( ErrorOutput(), "Invalid USBTMC response.\n" );

		TMC_Clear( device );

		return ( FALSE );
	}

	if ( ( ! written ) && ( ! ( *attributes & ( TMC_EOM | TMC_TERMCHAR ) ) ) )
	{
		TMC_Clear( device );
	}

	return ( written );
}

// --

BOOL
TMC_Read( struct TMCDevice *device, BPTR output, S32 termchar )
{
	U32 remaining;
	U32 packet;
	U32 maxPayload;
	U32 wanted;
	U32 length;
	U8 attributes;
	U8 tag;

	packet = device->In->EndPointMax;
	// Leave room for allowable alignment and the terminating short packet.
	maxPayload = TMC_BUFFER - ( TMC_BUFFER % packet ) - TMC_HEADER - packet;
	remaining = TMC_RESPONSE_MAX;

	while( remaining )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			FPrintf( ErrorOutput(), "USBTMC transfer interrupted.\n" );

			TMC_Clear( device );

			return ( FALSE );
		}

		wanted = ( remaining < maxPayload ) ? remaining : maxPayload;

		tag = TMC_NextTag( device );

		if ( ! tag )
		{
			TMC_Clear( device );

			return ( FALSE );
		}

		TMC_RequestIn( device->Out->Buffers[0], tag, wanted, termchar );

		if ( ( ! TMC_Send( device, TMC_HEADER, tag ) ) ||
			( ! TMC_ReadReply( device, tag, wanted, output, termchar, &length, &attributes ) ) )
		{
			return ( FALSE );
		}

		if ( attributes & ( TMC_EOM | TMC_TERMCHAR ) )
		{
			return ( TRUE );
		}

		remaining -= length;
	}

	FPrintf( ErrorOutput(), "USBTMC response exceeded %lu bytes.\n", TMC_RESPONSE_MAX );

	TMC_Clear( device );

	return ( FALSE );
}

// --
