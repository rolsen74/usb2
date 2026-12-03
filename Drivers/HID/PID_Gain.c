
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
	const struct HID_PIDGainField *field;

	U8 *data;
	U32 length;
	U32 offset;
	U32 value;
	U32 result;
	U8 width;
	U8 id;
	U8 type;

	id = gain->ReportID;
	type = gain->Write == USB2_PID_GAIN_WRITE_OUTPUT ? USB2_PID_OUTPUT : USB2_PID_FEATURE;

	length = HID_PID_Length( hd, id, type );

	if ( ! length )
	{
		return ( 0 );
	}

	field = &hd->Layouts[id]->PIDGain[type - USB2_PID_OUTPUT];
	offset = field->Offset;
	width = field->Size;

	if ( ( ! width ) || ( width > 32 ) || ( field->Ambiguous ) ||
		( offset < ( id ? 8U : 0U ) ) || ( offset > length * 8 ) || ( width > length * 8 - offset ) )
	{
		return ( 0 );
	}

	// Replaying a different data field in the same Feature report can have side effects.
	if ( ( gain->Write ) && ( ( field->DataFields != 1 ) ||
		( ! HID_Raw_Length( hd, id, type, TRUE ) ) ||
		( gain->Value < field->Minimum ) || ( gain->Value > field->Maximum ) ) )
	{
		return ( 0 );
	}

	data = MEM_ALLOCVEC( length, type == USB2_PID_OUTPUT );

	if ( ! data )
	{
		return ( 0 );
	}

	result = 0;

	if ( type == USB2_PID_OUTPUT )
	{
		if ( id )
		{
			data[0] = id;
		}

		WriteValue( data, offset, width, gain->Value );

		if ( HID_Write_Output( usbbase, hd, NULL, id, data, length ) )
		{
			gain->Minimum = field->Minimum;
			gain->Maximum = field->Maximum;
			result = sizeof( *gain );
		}

		MEM_FREEVEC( data );

		return ( result );
	}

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

	if ( ( value >= field->Minimum ) && ( value <= field->Maximum ) &&
		( ( ! gain->Write ) || ( value == gain->Value ) ) )
	{
		gain->Value = value;
		gain->Minimum = field->Minimum;
		gain->Maximum = field->Maximum;
		result = sizeof( *gain );
	}

done:
	SEMAPHORE_RELEASE( &hd->Semaphore );

	MEM_FREEVEC( data );

	return ( result );
}

// --
