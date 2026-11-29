
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_CONTROL_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )
#define NCM_CONTROL_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define NCM_RECEIVE_MAX 16384U

// --

S32
NCM_Configure( struct devUnit *unit )
{
	U8 parameters[28];
	U8 input_size[4];
	U32 divisor;
	U32 remainder;
	U32 alignment;
	U32 frame;
	U32 ndp;
	U32 rx;
	U32 tx;
	U16 interface;
	U16 formats;

	interface = unit->unit_USBInterface->IFC_Num;

	if ( Wired_ControlRequest( unit, NCM_CONTROL_IN, 0x80, 0, interface, parameters, sizeof( parameters ) ) )
	{
		return ( FALSE );
	}

	formats = CDC_Get16( parameters + 2 );
	rx = CDC_Get32( parameters + 4 );
	tx = CDC_Get32( parameters + 16 );
	divisor = CDC_Get16( parameters + 20 );
	remainder = CDC_Get16( parameters + 22 );
	alignment = CDC_Get16( parameters + 24 );

	if ( ( CDC_Get16( parameters ) < sizeof( parameters ) ) || ( ! ( formats & 1 ) ) ||
		( rx < 2048 ) || ( ! divisor ) || ( remainder >= divisor ) ||
		( alignment < 4 ) || ( alignment & ( alignment - 1 ) ) )
	{
		return ( FALSE );
	}

	ndp = ( 12 + alignment - 1 ) & ~( alignment - 1 );
	frame = ndp + 16;
	frame += ( remainder + divisor - ( ( frame + 14 ) % divisor ) ) % divisor;

	if ( ( frame + ETHERNET_MTU > tx ) || ( frame + ETHERNET_MTU > NCM_RECEIVE_MAX ) )
	{
		return ( FALSE );
	}

	rx = ( rx > NCM_RECEIVE_MAX ) ? NCM_RECEIVE_MAX : rx;

	CDC_Put16( input_size, rx );

	CDC_Put16( input_size + 2, 0 );

	if ( ( ( formats & 2 ) && ( Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x84, 0, interface, NULL, 0 ) ) ) ||
		( Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x86, 0, interface, input_size, sizeof( input_size ) ) ) ||
		( ( unit->unit_NCMCapabilities & 0x10 ) &&
		( Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x8a, 0, interface, NULL, 0 ) ) ) )
	{
		return ( FALSE );
	}

	unit->unit_CDCReceiveSize = rx;
	unit->unit_CDCSendSize = frame + ETHERNET_MTU;
	unit->unit_NCMNDP = ndp;
	unit->unit_NCMFrame = frame;

	return ( TRUE );
}

// --
