
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S8
SetMode( struct VideoUnit *unit, const struct VideoMode *requested )
{
	struct VideoMode previous;

	S8 error;

	if ( ( unit->StreamConfigured ) &&
		( ( ( ! unit->StreamAltActive ) && ( ! unit->OV534StopPending ) ) || ( unit->Stream ) ) &&
		( unit->FormatIndex == requested->FormatIndex ) &&
		( unit->FrameIndex == requested->FrameIndex ) &&
		( unit->Format.FrameInterval == requested->Format.FrameInterval ) )
	{
		return ( 0 );
	}

	CopyMem( &unit->SelectedMode, &previous, sizeof( previous ) );
	previous.Format = unit->Format;

	error = Video_Stream_Close( unit );

	unit->IsoBuffers.Size = 0;

	if ( error )
	{
		return ( error );
	}

	if ( Video_Stream_Open( unit, requested ) )
	{
		if ( unit->Format.FrameInterval != requested->Format.FrameInterval )
		{
#ifndef USB2_QUIET
			DebugPrintF( "USB Video: %04lx:%04lx unit %lu requested interval %lu, camera set %lu\n",
				unit->Format.VendorID, unit->Format.DeviceID, unit->UnitNr,
				requested->Format.FrameInterval, unit->Format.FrameInterval );
#endif
		}

		return ( 0 );
	}

	if ( unit->USBDetached )
	{
		return ( USB2Err_Device_Detached );
	}

	// Restore the previous stream if the camera rejects the new mode.
	if ( ! Video_Stream_Open( unit, & previous ) )
	{
		unit->Format = previous.Format;
		unit->FormatIndex = previous.FormatIndex;
		unit->FrameIndex = previous.FrameIndex;
	}

	return ( unit->USBDetached ? USB2Err_Device_Detached : IOERR_OPENFAIL );
}

// --
SEC_CODE S8
Video_Set_Mode( struct VideoUnit *unit, U32 number )
{
	struct VideoMode requested;

	if ( unit->USBDetached )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( unit->ReadActive )
	{
		return ( IOERR_UNITBUSY );
	}

	if ( ! number )
	{
		CopyMem( &unit->DefaultMode, &requested, sizeof( requested ) );
	}
	else if ( ! Video_Parse( unit, number, &requested ) )
	{
		return ( IOERR_BADADDRESS );
	}

	return ( SetMode( unit, &requested ) );
}

// --

SEC_CODE S8
Video_Set_Interval( struct VideoUnit *unit, U32 interval )
{
	struct VideoMode requested;

	const U8 *frame;

	if ( unit->USBDetached )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( ( unit->Stream ) || ( unit->ReadActive ) )
	{
		return ( IOERR_UNITBUSY );
	}

	frame = unit->SelectedMode.FrameDescriptor;

	if ( ( ! frame ) || ( ! Video_ValidInterval( frame, frame[0], interval ) ) )
	{
		return ( IOERR_BADADDRESS );
	}

	CopyMem( &unit->SelectedMode, &requested, sizeof( requested ) );

	requested.Format.FrameInterval = interval;

	return ( SetMode( unit, &requested ) );
}

// --
