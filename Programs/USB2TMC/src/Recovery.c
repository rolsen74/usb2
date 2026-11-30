
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

#define TMC_INIT_ABORT_OUT 1
#define TMC_CHECK_ABORT_OUT 2
#define TMC_INIT_ABORT_IN 3
#define TMC_CHECK_ABORT_IN 4
#define TMC_INIT_CLEAR 5
#define TMC_CHECK_CLEAR 6
#define TMC_STATUS_PENDING 2
#define TMC_STATUS_FAILED 0x80
#define TMC_FIFO_NOT_EMPTY 1
#define TMC_RECOVERY_TIMEOUT 500000U

// --

static S32
TMC_Drain( struct TMCDevice *device, U64 deadline )
{
	U32 size;
	U32 timeout;
	S32 actual;

	// A packet-aligned request ends early only on a short packet (including a ZLP).
	size = TMC_BUFFER - ( TMC_BUFFER % device->In->EndPointMax );

	while( ( timeout = TMC_TimeLeft( deadline ) ) )
	{
		actual = TMC_Bulk( device->In, TRUE, size, ( timeout < TMC_RECOVERY_TIMEOUT ? timeout : TMC_RECOVERY_TIMEOUT ) );

		if ( actual == USB2Err_Host_Timeout )
		{
			continue;
		}

		if ( actual < 0 )
		{
			return ( actual );
		}

		if ( (U32) actual < size )
		{
			return ( 0 );
		}
	}

	return ( USB2Err_Host_Timeout );
}

// --

static S32
TMC_CheckRecovery( struct TMCDevice *device, U8 type, U8 request, U16 index, U16 size, U64 deadline )
{
	U8 reply[8];
	U32 timeout;
	S32 status;
	S32 error;

	while( ( timeout = TMC_TimeLeft( deadline ) ) )
	{
		status = TMC_Control( device, type, request, 0, index, reply, size,
			( timeout < TMC_RECOVERY_TIMEOUT ? timeout : TMC_RECOVERY_TIMEOUT ) );

		if ( status == USB2Err_Host_Timeout )
		{
			continue;
		}

		if ( status == TMC_STATUS_SUCCESS )
		{
			return ( 0 );
		}

		if ( status != TMC_STATUS_PENDING )
		{
			FPrintf( ErrorOutput(), "USBTMC recovery request %lu failed (status %ld).\n", (U32) request, status );

			return ( status < 0 ? status : -1 );
		}

		if ( ( request != TMC_CHECK_ABORT_OUT ) && ( reply[1] & TMC_FIFO_NOT_EMPTY ) )
		{
			error = TMC_Drain( device, deadline );

			if ( error )
			{
				return ( error );
			}
		}

		Delay( 1 );
	}

	FPrintf( ErrorOutput(), "USBTMC recovery request %lu timed out.\n", (U32) request );

	return ( USB2Err_Host_Timeout );
}

// --

BOOL
TMC_Clear( struct TMCDevice *device )
{
	U8 reply[2];
	S32 status;

	status = TMC_Control( device, REQTYPE_Standard | REQTYPE_EndPoint, REQCODE_Get_Status, 0,
		device->InAddress, reply, sizeof( reply ), TMC_RECOVERY_TIMEOUT );

	if ( ( status < 0 ) || ( ( status & 1 ) && ( ! USB2_EPRes_Destall( device->In ) ) ) )
	{
		FPrintf( ErrorOutput(), "Could not check or clear the USBTMC Bulk-IN halt.\n" );

		return ( FALSE );
	}

	status = TMC_Control( device, TMC_INTERFACE, TMC_INIT_CLEAR, 0, device->Interface, reply, 1, TMC_RECOVERY_TIMEOUT );

	if ( status != TMC_STATUS_SUCCESS )
	{
		FPrintf( ErrorOutput(), "USBTMC INITIATE_CLEAR failed (status %ld).\n", status );

		return ( FALSE );
	}

	if ( TMC_CheckRecovery( device, TMC_INTERFACE, TMC_CHECK_CLEAR, device->Interface, 2, TMC_Now() + TMC_TIMEOUT ) )
	{
		return ( FALSE );
	}

	if ( ! USB2_EPRes_Destall( device->Out ) )
	{
		FPrintf( ErrorOutput(), "Could not clear the USBTMC Bulk-OUT halt.\n" );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
TMC_Abort( struct TMCDevice *device, BOOL read, U8 tag )
{
	U64 deadline;
	U8 reply[2];
	U8 address;
	S32 status;

	address = read ? device->InAddress : device->OutAddress;

	status = TMC_Control( device, TMC_ENDPOINT, read ? TMC_INIT_ABORT_IN : TMC_INIT_ABORT_OUT,
		tag, address, reply, sizeof( reply ), TMC_RECOVERY_TIMEOUT );

	if ( status == TMC_STATUS_FAILED )
	{
		// The transfer has already ended and the Bulk-OUT FIFO is empty.
		return ( 0 );
	}

	if ( ( status != TMC_STATUS_SUCCESS ) || ( reply[1] != tag ) )
	{
		return ( status < 0 ? status : -1 );
	}

	deadline = TMC_Now() + TMC_TIMEOUT;

	if ( read )
	{
		status = TMC_Drain( device, deadline );

		// Poll abort status after receiving the terminating short packet.
		if ( status )
		{
			return ( status );
		}
	}

	status = TMC_CheckRecovery( device, TMC_ENDPOINT, read ? TMC_CHECK_ABORT_IN : TMC_CHECK_ABORT_OUT,
		address, 8, deadline );

	if ( ( ! status ) && ( ! read ) && ( ! USB2_EPRes_Destall( device->Out ) ) )
	{
		return ( -1 );
	}

	return ( status );
}

// --

void
TMC_Recover( struct TMCDevice *device, BOOL read, U8 tag, S32 error )
{
	if ( error == USB2Err_Device_Detached )
	{
		return;
	}

	if ( ( read ) && ( error == USB2Err_Host_Stall ) && ( ! USB2_EPRes_Destall( device->In ) ) )
	{
		FPrintf( ErrorOutput(), "Could not clear the USBTMC Bulk-IN halt.\n" );

		return;
	}

	error = TMC_Abort( device, read, tag );

	// Aborting a bulk transfer alone does not discard the rest of its message.
	if ( error != USB2Err_Device_Detached )
	{
		TMC_Clear( device );
	}
}

// --
