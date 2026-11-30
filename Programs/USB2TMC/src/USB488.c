
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

#define TMC488_READ_STATUS_BYTE 128
#define TMC488_INTERRUPT_BUSY 0x20
#define TMC488_NOTIFY_FLAG 0x80
#define TMC488_NOTIFY_SRQ ( TMC488_NOTIFY_FLAG | 1 )
#define TMC488_NOTIFICATION_SIZE 2
#define TMC_VENDOR_NOTIFY_MASK 0xc0
#define TMC_VENDOR_NOTIFY 0x40

// --

static BOOL
PrepareInterrupt( struct TMCDevice *device )
{
	if ( ! device->InterruptAddress )
	{
		if ( ( device->USB488InterfaceCaps & TMC488_IEEE488_2 ) || ( device->USB488DeviceCaps & TMC488_CAN_SRQ ) )
		{
			FPrintf( ErrorOutput(), "The USB488 interface is missing its required Interrupt-IN endpoint.\n" );

			return ( FALSE );
		}

		return ( TRUE );
	}

	if ( ! device->Interrupt )
	{
		device->Interrupt = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, (U32) device->Interface,
			USB2Tag_EPRes_EndPointNr, (U32) device->InterruptAddress, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
			USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );
	}

	if ( ! device->Interrupt )
	{
		FPrintf( ErrorOutput(), "Could not obtain the USB488 Interrupt-IN endpoint.\n" );

		return ( FALSE );
	}

	if ( device->Interrupt->EndPointMax < TMC488_NOTIFICATION_SIZE )
	{
		FPrintf( ErrorOutput(), "The USB488 Interrupt-IN packet size is too small.\n" );

		return ( FALSE );
	}

	return ( TMC488_LoadVendorState( device ) );
}

// --

static S32
ReadInterruptPacket( struct USB2_EPResource *interrupt, U64 deadline, BOOL *cancelled )
{
	struct USB2_IORequest *io;

	U32 timeout;
	S32 error;

	*cancelled = CheckSignal( SIGBREAKF_CTRL_C ) != 0;

	if ( *cancelled )
	{
		return ( IOERR_ABORTED );
	}

	timeout = TMC_TimeLeft( deadline );

	if ( ! timeout )
	{
		return ( USB2Err_Host_Timeout );
	}

	io = interrupt->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = interrupt->Buffers[0];
	io->io_Length = interrupt->EndPointMax;
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = timeout;

	SendIO( (PTR) io );

	while( ! CheckIO( (PTR) io ) )
	{
		if ( Wait( interrupt->MsgPortBit | SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C )
		{
			*cancelled = TRUE;

			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		*cancelled = TRUE;
	}

	if ( error )
	{
		return ( error );
	}

	if ( io->io_Actual > interrupt->EndPointMax )
	{
		return ( USB2Err_Host_Overflow );
	}

	return ( io->io_Actual );
}

// --

static BOOL
ReadNotification( struct TMCDevice *device, U64 deadline, U8 *notification )
{
	struct USB2_EPResource *interrupt;

	const U8 *packet;
	S32 actual;
	BOOL cancelled;

	interrupt = device->Interrupt;
	packet = interrupt->Buffers[0];
	notification[0] = 0;
	notification[1] = 0;

	actual = ReadInterruptPacket( interrupt, deadline, &cancelled );

	if ( ( actual >= 0 ) && ( ( device->VendorPending ) ||
		( ( actual > 0 ) && ( ( packet[0] & TMC_VENDOR_NOTIFY_MASK ) == TMC_VENDOR_NOTIFY ) ) ) )
	{
		// Remember a full vendor packet across invocations, even if Ctrl-C arrived with it.
		if ( ! TMC488_SaveVendorState( device, actual == (S32) interrupt->EndPointMax ) )
		{
			return ( FALSE );
		}

		while( ( device->VendorPending ) && ( ! cancelled ) )
		{
			actual = ReadInterruptPacket( interrupt, deadline, &cancelled );

			if ( actual < 0 )
			{
				break;
			}

			if ( ( actual < (S32) interrupt->EndPointMax ) && ( ! TMC488_SaveVendorState( device, FALSE ) ) )
			{
				return ( FALSE );
			}
		}
	}
	else if ( ( ! cancelled ) && ( actual == TMC488_NOTIFICATION_SIZE ) && ( packet[0] & TMC488_NOTIFY_FLAG ) )
	{
		memcpy( notification, packet, TMC488_NOTIFICATION_SIZE );
	}
	else if ( ( ! cancelled ) && ( actual > 0 ) && ( packet[0] & TMC488_NOTIFY_FLAG ) )
	{
		FPrintf( ErrorOutput(), "Invalid USB488 notification length (%ld bytes).\n", actual );

		return ( FALSE );
	}

	if ( cancelled )
	{
		actual = IOERR_ABORTED;
	}

	switch ( actual )
	{
		case IOERR_ABORTED:
			FPrintf( ErrorOutput(), "USB488 notification wait interrupted.\n" );

			return ( FALSE );

		case USB2Err_Host_Timeout:
			FPrintf( ErrorOutput(), "USB488 notification wait timed out.\n" );

			return ( FALSE );

		case USB2Err_Host_Stall:
			USB2_EPRes_Destall( interrupt );
			break;
	}

	if ( actual < 0 )
	{
		FPrintf( ErrorOutput(), "USB488 Interrupt-IN read failed (%ld).\n", actual );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
ReportServiceRequest( const U8 *notification )
{
	if ( notification[0] == TMC488_NOTIFY_SRQ )
	{
		FPrintf( ErrorOutput(), "USB488 service request, status byte $%02lx.\n", (U32) notification[1] );
	}
}

// --

BOOL
TMC488_ReadStatus( struct TMCDevice *device, U8 *statusByte )
{
	U64 deadline;
	U32 timeout;
	U8 reply[3];
	U8 notification[TMC488_NOTIFICATION_SIZE];
	U8 tag;
	S32 status;

	if ( ! PrepareInterrupt( device ) )
	{
		return ( FALSE );
	}

	deadline = TMC_Now() + TMC_TIMEOUT;

	while( TMC_TimeLeft( deadline ) )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			FPrintf( ErrorOutput(), "USB488 status read interrupted.\n" );

			return ( FALSE );
		}

		tag = TMC488_NextStatusTag( device );

		if ( ! tag )
		{
			return ( FALSE );
		}

		timeout = TMC_TimeLeft( deadline );

		if ( ! timeout )
		{
			break;
		}

		status = TMC_Control( device, TMC_INTERFACE, TMC488_READ_STATUS_BYTE, tag, device->Interface,
			reply, sizeof( reply ), timeout );

		if ( ( ( status == TMC_STATUS_SUCCESS ) || ( status == TMC488_INTERRUPT_BUSY ) ) &&
			( ( reply[1] != tag ) || ( ( device->Interrupt ) && ( reply[2] ) ) ) )
		{
			FPrintf( ErrorOutput(), "Invalid USB488 status control response.\n" );

			return ( FALSE );
		}

		if ( status == TMC_STATUS_SUCCESS )
		{

			if ( ! device->Interrupt )
			{
				*statusByte = reply[2];

				return ( TRUE );
			}

			while( ReadNotification( device, deadline, notification ) )
			{
				if ( notification[0] == ( TMC488_NOTIFY_FLAG | tag ) )
				{
					*statusByte = notification[1];

					return ( TRUE );
				}

				ReportServiceRequest( notification );
			}

			return ( FALSE );
		}

		if ( ( status != TMC488_INTERRUPT_BUSY ) || ( ! device->Interrupt ) )
		{
			FPrintf( ErrorOutput(), "USB488 READ_STATUS_BYTE failed (status %ld).\n", status );

			return ( FALSE );
		}

		// Drain one notification before retrying a busy status request.
		if ( ! ReadNotification( device, deadline, notification ) )
		{
			return ( FALSE );
		}

		ReportServiceRequest( notification );
	}

	FPrintf( ErrorOutput(), "USB488 status read timed out.\n" );

	return ( FALSE );
}

// --

BOOL
TMC488_WaitSRQ( struct TMCDevice *device, U8 *statusByte )
{
	U64 deadline;
	U8 notification[TMC488_NOTIFICATION_SIZE];

	if ( ! ( device->USB488DeviceCaps & TMC488_CAN_SRQ ) )
	{
		FPrintf( ErrorOutput(), "The instrument does not advertise USB488 service requests.\n" );

		return ( FALSE );
	}

	if ( ! PrepareInterrupt( device ) )
	{
		return ( FALSE );
	}

	deadline = TMC_Now() + TMC_TIMEOUT;

	while( ReadNotification( device, deadline, notification ) )
	{
		if ( notification[0] == TMC488_NOTIFY_SRQ )
		{
			*statusByte = notification[1];

			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

BOOL
TMC488_Panel( struct TMCDevice *device, enum TMC488PanelRequest request, U16 value )
{
	U8 reply[1];
	S32 status;

	if ( ! ( device->USB488InterfaceCaps & TMC488_CAN_PANEL ) )
	{
		FPrintf( ErrorOutput(), "The instrument does not advertise USB488 panel controls.\n" );

		return ( FALSE );
	}

	status = TMC_Control( device, TMC_INTERFACE, request, value, device->Interface,
		reply, sizeof( reply ), TMC_TIMEOUT );

	if ( status != TMC_STATUS_SUCCESS )
	{
		FPrintf( ErrorOutput(), "USB488 panel control %lu failed (status %ld).\n", (U32) request, status );

		return ( FALSE );
	}

	return ( TRUE );
}

// --
