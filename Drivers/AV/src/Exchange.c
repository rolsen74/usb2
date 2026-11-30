
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

static U32
Get32( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

static void
Put32( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

// --

static U32
PaddedSize( U32 payload )
{
	return ( ( AV_HEADER_SIZE + payload + AV_ALIGNMENT - 1 ) & ~( AV_ALIGNMENT - 1 ) );
}

// --

static S32
Write( struct AVFunction *av, const U8 *header, const U8 *payload, U32 size )
{
	struct USB2_IORequest *io;

	U8 *buffer;
	U32 padded;
	U32 position;
	U32 amount;
	U32 copy;
	U32 index;

	io = av->Out->IORequests[0];
	buffer = av->Out->Buffers[0];

	padded = PaddedSize( size );

	// A Null message ends a transfer whose last data packet would be full.
	if ( ! ( padded % av->Out->EndPointMax ) )
	{
		padded += AV_ALIGNMENT;
	}

	for ( position = 0; position < padded; position += amount )
	{
		if ( AV_CheckStop( av ) )
		{
			return ( FALSE );
		}

		amount = MIN( padded - position, AV_BUFFER_SIZE );
		copy = 0;

		if ( ! position )
		{
			IExec->CopyMem( header, buffer, AV_HEADER_SIZE );

			copy = AV_HEADER_SIZE;
		}

		index = position + copy - AV_HEADER_SIZE;

		if ( index < size )
		{
			index = MIN( size - index, amount - copy );

			IExec->CopyMem( payload + position + copy - AV_HEADER_SIZE, buffer + copy, index );

			copy += index;
		}

		for ( index = copy; index < amount; index++ )
		{
			buffer[index] = 0;
		}

		io->io_Command = CMD_WRITE;
		io->io_Data = buffer;
		io->io_Length = amount;
		io->io_TimeOut = AV_TIMEOUT;
		io->io_AddZeroPackets = ( position + amount == padded ) && ( ! ( amount % av->Out->EndPointMax ) );

		if ( ( IExec->DoIO( (PTR) io ) ) || ( io->io_Actual != amount ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
Read( struct AVFunction *av, U8 *data, U32 size )
{
	struct USB2_IORequest *io;

	U32 amount;
	U32 empty;

	io = av->In->IORequests[0];
	empty = 0;

	while ( size )
	{
		if ( av->ReceiveOffset == av->ReceiveSize )
		{
			if ( AV_CheckStop( av ) )
			{
				return ( FALSE );
			}

			io->io_Command = CMD_READ;
			io->io_Data = av->In->Buffers[0];
			io->io_Length = AV_BUFFER_SIZE;
			io->io_TimeOut = AV_TIMEOUT;

			if ( ( IExec->DoIO( (PTR) io ) ) || ( io->io_Actual > AV_BUFFER_SIZE ) )
			{
				return ( FALSE );
			}

			av->ReceiveOffset = 0;
			av->ReceiveSize = io->io_Actual;

			if ( av->ReceiveSize )
			{
				empty = 0;
			}
			else if ( ++empty == 8 )
			{
				return ( FALSE );
			}
		}

		amount = MIN( size, av->ReceiveSize - av->ReceiveOffset );

		if ( ( data ) && ( amount ) )
		{
			IExec->CopyMem( av->In->Buffers[0] + av->ReceiveOffset, data, amount );

			data += amount;
		}

		av->ReceiveOffset += amount;
		size -= amount;
	}

	return ( TRUE );
}

// --

static S32
ReadResponse( struct AVFunction *av, const U8 *header, struct AVRequest *request )
{
	U8 reply[AV_HEADER_SIZE];
	U32 attempt;
	U32 flags;
	U32 length;
	U32 padded;
	U32 type;
	S32 result;

	for ( attempt = 0; attempt < 128; attempt++ )
	{
		if ( ! Read( av, reply, sizeof( reply ) ) )
		{
			return ( USB2_AV_IO_ERROR );
		}

		flags = Get32( reply );

		length = Get32( reply + 12 );

		if ( length > USB2_AV_MAX_PAYLOAD )
		{
			return ( USB2_AV_BAD_RESPONSE );
		}

		padded = PaddedSize( length ) - AV_HEADER_SIZE;
		type = ( flags >> 16 ) & 15;

		if ( ( ! flags && ! length ) || ( ( flags & 0xffff ) && ( type == 4 ) ) )
		{
			if ( ! Read( av, NULL, padded ) )
			{
				return ( USB2_AV_IO_ERROR );
			}

			continue;
		}

		if ( ( ( flags & 0x7fffffff ) != Get32( header ) ) ||
			( Get32( reply + 4 ) != Get32( header + 4 ) ) ||
			( Get32( reply + 8 ) != Get32( header + 8 ) ) ||
			( ( length ) && ( ( flags & 0x80000000 ) || ( type == USB2_AV_SET ) ) ) )
		{
			return ( USB2_AV_BAD_RESPONSE );
		}

		if ( length > request->Capacity )
		{
			if ( ! Read( av, NULL, padded ) )
			{
				return ( USB2_AV_IO_ERROR );
			}

			request->Actual = length;

			return ( USB2_AV_SHORT_BUFFER );
		}

		if ( ( ! Read( av, request->Output, length ) ) || ( ! Read( av, NULL, padded - length ) ) )
		{
			return ( USB2_AV_IO_ERROR );
		}

		request->Actual = length;
		result = ( flags & 0x80000000 ) ? USB2_AV_REJECTED : USB2_AV_OK;

		return ( result );
	}

	return ( USB2_AV_BAD_RESPONSE );
}

// --

S32
AV_Exchange( struct AVFunction *av, struct AVRequest *request )
{
	const struct USB2_AVCommand *command;

	U8 header[AV_HEADER_SIZE];
	S32 result;

	if ( ( ! av->Active ) && ( ! AV_Open( av ) ) )
	{
		return ( USB2_AV_IO_ERROR );
	}

	command = &request->Command;

	Put32( header, command->Entity | ( (U32) command->Type << 16 ) | ( (U32) command->Property << 20 ) );

	Put32( header + 4, command->Selector | ( (U32) command->OutputChannel << 16 ) );

	Put32( header + 8, command->InputChannel | ( (U32) command->InputPin << 16 ) );

	Put32( header + 12, request->Size );

	if ( Write( av, header, request->Input, request->Size ) )
	{
		result = ReadResponse( av, header, request );
	}
	else
	{
		result = USB2_AV_IO_ERROR;
	}

	if ( ( result == USB2_AV_IO_ERROR ) || ( result == USB2_AV_BAD_RESPONSE ) )
	{
		AV_Close( av );
	}

	return ( result );
}

// --
