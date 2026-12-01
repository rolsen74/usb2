
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"
#include "PID.h"

// --

SEC_CODE static U32
ReadValue( const U8 *data, U32 offset, U8 size )
{
	U32 value;
	U32 bit;

	value = 0;

	for ( bit = 0; bit < size; bit++, offset++ )
	{
		value |= (U32) ( ( data[offset / 8] >> ( offset % 8 ) ) & 1 ) << bit;
	}

	return ( value );
}

// --

SEC_CODE static void
WriteValue( U8 *data, U32 offset, U8 size, U32 value )
{
	U32 bit;
	U8 mask;

	for ( bit = 0; bit < size; bit++, offset++, value >>= 1 )
	{
		mask = 1U << ( offset % 8 );
		data[offset / 8] = ( data[offset / 8] & ~mask ) | ( ( value & 1 ) ? mask : 0 );
	}
}

// --

SEC_CODE U32
HID_PID_Gain( struct USBBase *usbbase, struct HIDData *hd, struct USB2_PIDGain *gain )
{
	const struct HID_ReportLayout *layout;

	U8 *data;
	U32 length;
	U32 offset;
	U32 value;
	U32 result;
	U32 number;
	U8 width;
	U8 id;

	id = gain->ReportID;

	length = HID_PID_Length( hd, id, USB2_PID_FEATURE );

	if ( ! length )
	{
		return ( 0 );
	}

	layout = hd->Layouts[id];
	offset = layout->PIDGainOffset;
	width = layout->PIDGainSize;

	if ( ( ! width ) || ( width > 32 ) || ( layout->PIDGainAmbiguous ) ||
		( offset < ( id ? 8U : 0U ) ) || ( offset > length * 8 ) || ( width > length * 8 - offset ) )
	{
		return ( 0 );
	}

	if ( hd->Layouts[0] )
	{
		for ( number = 1; number < 256; number++ )
		{
			if ( hd->Layouts[number] )
			{
				return ( 0 );
			}
		}
	}

	// Replaying a different data field in the same Feature report can have side effects.
	if ( ( gain->Write ) && ( ( layout->PIDFeatureDataItems != 1 ) ||
		( gain->Value < layout->PIDGainMinimum ) || ( gain->Value > layout->PIDGainMaximum ) ) )
	{
		return ( 0 );
	}

	data = MEM_ALLOCVEC( length, FALSE );

	if ( ! data )
	{
		return ( 0 );
	}

	result = 0;

	SEMAPHORE_OBTAIN( &hd->Semaphore );

	if ( ! HID_PID_Control( usbbase, hd, id, USB2_PID_FEATURE, TRUE, data, length ) )
	{
		goto done;
	}

	if ( gain->Write )
	{
		WriteValue( data, offset, width, gain->Value );

		if ( ( ! HID_PID_Control( usbbase, hd, id, USB2_PID_FEATURE, FALSE, data, length ) ) ||
			( ! HID_PID_Control( usbbase, hd, id, USB2_PID_FEATURE, TRUE, data, length ) ) )
		{
			goto done;
		}
	}

	value = ReadValue( data, offset, width );

	if ( ( value >= layout->PIDGainMinimum ) && ( value <= layout->PIDGainMaximum ) &&
		( ( ! gain->Write ) || ( value == gain->Value ) ) )
	{
		gain->Value = value;
		gain->Minimum = layout->PIDGainMinimum;
		gain->Maximum = layout->PIDGainMaximum;
		result = sizeof( *gain );
	}

done:
	SEMAPHORE_RELEASE( &hd->Semaphore );

	MEM_FREEVEC( data );

	return ( result );
}

// --
