
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"
#include <dos/dos.h>

// --

U32
AV_Get32( const U8 *data )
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
	S32 failed;

	io = av->Out->IORequests[0];
	buffer = av->Out->Buffers[0];

	while ( av->NullPending )
	{
		if ( ( AV_CheckStop( av ) ) || ( AV_Cancelled( av->Exchange ) ) || ( ! AV_ServiceControl( av ) ) )
		{
			return ( FALSE );
		}

		if ( av->NullPending )
		{
			av->Stopped |= ( IExec->Wait( AV_ServiceMask( av ) ) & SIGBREAKF_CTRL_C ) != 0;
		}
	}

	padded = PaddedSize( size );

	// A Null message ends a transfer whose last data packet would be full.
	if ( ! ( padded % av->Out->EndPointMax ) )
	{
		padded += AV_ALIGNMENT;
	}

	for ( position = 0; position < padded; position += amount )
	{
		if ( ( AV_CheckStop( av ) ) || ( AV_Cancelled( av->Exchange ) ) || ( ! AV_ServiceControl( av ) ) )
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

			IExec->CopyMem( payload + ( position + copy - AV_HEADER_SIZE ), buffer + copy, index );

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

		failed = FALSE;

		IExec->SendIO( (PTR) io );

		while ( ! IExec->CheckIO( (PTR) io ) )
		{
			if ( ( AV_CheckStop( av ) ) || ( AV_Cancelled( av->Exchange ) ) || ( ! AV_ServiceControl( av ) ) )
			{
				failed = TRUE;

				if ( ! IExec->CheckIO( (PTR) io ) )
				{
					IExec->AbortIO( (PTR) io );
				}

				break;
			}

			if ( ! IExec->CheckIO( (PTR) io ) )
			{
				av->Stopped |= ( IExec->Wait( AV_ServiceMask( av ) ) & SIGBREAKF_CTRL_C ) != 0;
			}
		}

		if ( ( IExec->WaitIO( (PTR) io ) ) || ( failed ) || ( io->io_Actual != amount ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

S32
AV_Exchange( struct AVFunction *av, struct AVRequest *request )
{
	const struct USB2_AVCommand *command;

	U8 header[AV_HEADER_SIZE];
	U32 started;
	S32 result;
	S32 written;
	S32 receive_ok;

	if ( av->ControlFault )
	{
		return ( USB2_AV_RECOVERY_FAILED );
	}

	if ( ( ! av->Active ) && ( ! AV_Open( av ) ) )
	{
		return ( av->RecoveryFailed ? USB2_AV_RECOVERY_FAILED : USB2_AV_IO_ERROR );
	}

	command = &request->Command;
	result = USB2_AV_IO_ERROR;

	Put32( header, command->Entity | ( (U32) command->Type << 16 ) | ( (U32) command->Property << 20 ) );

	Put32( header + 4, command->Selector | ( (U32) command->OutputChannel << 16 ) );

	Put32( header + 8, command->InputChannel | ( (U32) command->InputPin << 16 ) );

	Put32( header + 12, request->Size );

	av->Exchange = request;
	av->ReceiveError = USB2_AV_OK;
	av->Writing = TRUE;

	written = Write( av, header, request->Input, request->Size );

	av->Writing = FALSE;
	started = av->Ticks;

	if ( ! written && av->ReceiveError )
	{
		result = av->ReceiveError;
	}

	if ( written )
	{
		while ( ( ! AV_CheckStop( av ) ) && ( ! AV_Cancelled( request ) ) )
		{
			receive_ok = AV_ServiceControl( av );

			if ( ! receive_ok )
			{
				result = av->ReceiveError;
				break;
			}

			if ( request->Complete )
			{
				result = request->Result;
				break;
			}

			if ( av->Ticks - started >= 100 )
			{
				break;
			}

			av->Stopped |= ( IExec->Wait( AV_ServiceMask( av ) ) & SIGBREAKF_CTRL_C ) != 0;
		}
	}

	av->Exchange = NULL;

	if ( ( request->Complete ) && ( ( result == USB2_AV_BAD_RESPONSE ) || ( result == USB2_AV_IO_ERROR ) ) )
	{
		// The response is valid even if a subsequent frame invalidates the pipe.
		AV_Close( av );

		return ( request->Result );
	}

	if ( AV_Cancelled( request ) )
	{
		result = USB2_AV_CANCELLED;
	}

	if ( ( result == USB2_AV_IO_ERROR ) || ( result == USB2_AV_BAD_RESPONSE ) || ( result == USB2_AV_CANCELLED ) )
	{
		if ( av->StreamIO )
		{
			// A control reset also disables the associated streaming interfaces.
			av->ControlFault = TRUE;
		}
		else if ( ! AV_Close( av ) )
		{
			result = USB2_AV_RECOVERY_FAILED;
		}
	}

	return ( result );
}

// --
