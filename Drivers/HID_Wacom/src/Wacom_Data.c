
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/Wacom.h"

// --

#define WACOM_BARREL 0x40
#define WACOM_ERASER 0x20

// --

S32
Wacom_Data( const U8 *data, U32 size, struct WacomSample *sample )
{
	U32 x;
	U32 y;
	S32 pressure;
	U8 switches;

	if ( ( ! data ) || ( size < WACOM_REPORT_SIZE ) || ( data[0] != WACOM_REPORT_ID ) )
	{
		return ( FALSE );
	}

	x = data[1] | ( (U32) data[2] << 8 );
	y = data[3] | ( (U32) data[4] << 8 );
	pressure = (S8) data[6] + 127;
	switches = 0;

	if ( data[5] & WACOM_BARREL )
	{
		switches |= 2;
	}

	if ( data[5] & WACOM_ERASER )
	{
		switches |= 4;
	}
	else if ( pressure > 0 )
	{
		switches |= 1;
	}

	sample->X = ( x > WACOM_MAX_X ) ? WACOM_MAX_X : x;
	sample->Y = ( y > WACOM_MAX_Y ) ? WACOM_MAX_Y : y;
	sample->Pressure = ( (U64) ( pressure > 0 ? pressure : 0 ) * 0x7fffffffU ) / 254;
	sample->Buttons = switches;

	return ( TRUE );
}

// --
