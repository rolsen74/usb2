
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Video_Stream_Open( struct VideoUnit *unit, const struct VideoMode *mode )
{
	struct USB2_DriverMessage *msg;
	struct USB2_ISOContinuation limits;

	U32 speed;
	U32 hcd;
	U32 period;
	U32 maximum;
	S8 error;

	if ( unit->USBDetached )
	{
		return ( FALSE );
	}

	msg = unit->StartMsg;
	CopyMem( mode, &unit->SelectedMode, sizeof( *mode ) );
	unit->Format = mode->Format;
	unit->FormatIndex = mode->FormatIndex;
	unit->FrameIndex = mode->FrameIndex;
	unit->EndPoint = unit->BulkEndPoint;
	unit->StreamAlt = 0;
	unit->StreamInterval = 0;
	unit->StreamPacketSize = 0;
	unit->IsoPacketCount = 0;
	unit->StreamConfigured = FALSE;
	unit->IsoScheduled = FALSE;

	if ( unit->OV534 )
	{
		unit->PayloadSize = VIDEO_OV534_READ_SIZE;

		error = Video_OV534_Init( unit );

		if ( error )
		{
			DebugPrintF( "USB Video: PlayStation Eye initialization failed, USB error %ld\n", (S32) error );

			return ( FALSE );
		}

		unit->StreamConfigured = TRUE;

		return ( TRUE );
	}

	if ( ! Video_Probe( unit ) )
	{
		return ( FALSE );
	}

	if ( ! unit->BulkEndPoint )
	{
		// Older stacks allocate shorter requests without isochronous results.
		if ( ( unit->Control->IORequests[0]->io_Message.mn_Length < sizeof( struct USB2_IORequest ) ) ||
			( ! Video_Select_Stream( unit, unit->PayloadSize ) ) )
		{
			return ( FALSE );
		}

		unit->IsoPacketCount = VIDEO_ISO_PACKETS;

		// Limit each high-speed batch regardless of the service interval.
		if ( ( unit->StreamInterval <= 3 ) &&
			( USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_Speed,
				& speed, sizeof( speed ) ) == sizeof( speed ) ) &&
			( speed == USBSPEED_High ) )
		{
			unit->IsoPacketCount = VIDEO_ISO_MAX_PACKETS >> ( unit->StreamInterval - 1 );

			if ( ( USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_HCDType,
				& hcd, sizeof( hcd ) ) != sizeof( hcd ) ) || ( hcd == HCDTYPE_XHCI ) )
			{
				unit->IsoPacketCount = MIN( unit->IsoPacketCount, 254 );
			}
			else if ( hcd == HCDTYPE_EHCI )
			{
				// Two linked 16 ms batches keep 32 ms on the EHCI schedule.
				unit->IsoPacketCount >>= 1;
			}
		}

		if ( ( USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_HCDType, & hcd, sizeof( hcd ) ) == sizeof( hcd ) ) &&
			( hcd == HCDTYPE_XHCI ) &&
			( USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_Speed, & speed, sizeof( speed ) ) == sizeof( speed ) ) &&
			( speed >= USBSPEED_Full ) && ( speed <= USBSPEED_Super ) &&
			( USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_ISOContinuation, & limits, sizeof( limits ) ) == sizeof( limits ) ) )
		{
			period = ( speed == USBSPEED_Full ? 1000U : 125U ) << ( unit->StreamInterval - 1 );
			maximum = MIN( limits.MaxBatchPackets, limits.MaxPairUsecs / 2 / period );

			if ( ( maximum ) && ( maximum >= ( limits.MinBatchUsecs + period - 1 ) / period ) )
			{
				unit->IsoPacketCount = MIN( maximum, MAX( unit->IsoPacketCount, ( limits.MinBatchUsecs + period - 1 ) / period ) );
				unit->IsoScheduled = TRUE;
			}
		}
	}

	unit->StreamConfigured = TRUE;

	return ( TRUE );
}

// --
