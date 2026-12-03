
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/timer.h>

// --

SEC_CODE S32
Audio_BADD_Function( struct AudioUnit *unit, U32 size )
{
	const U8 *data;

	U32 length;
	U32 interface;

	data = (PTR) unit->StartMsg->ConfigDescriptors;
	interface = 256;

	while( size >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			break;
		}

		if ( ( length >= 8 ) && ( data[1] == DSCTYPE_Interface_Association ) && ( data[4] == USBCLASS_Audio ) &&
			( data[5] >= 0x20 ) && ( data[5] <= 0x26 ) && ( data[6] == AUDIO_PROTOCOL_UAC3 ) &&
			( unit->InterfaceNr > data[2] ) && ( unit->InterfaceNr < data[2] + data[3] ) )
		{
			interface = data[2];
		}
		else if ( ( length >= 9 ) && ( data[1] == DSCTYPE_Interface ) && ( data[2] == interface ) &&
			( ! data[3] ) && ( data[5] == USBCLASS_Audio ) && ( data[6] == 1 ) && ( data[7] == AUDIO_PROTOCOL_UAC3 ) )
		{
			unit->BADDInterface = interface;

			return ( TRUE );
		}

		data += length;
		size -= length;
	}

	return ( FALSE );
}

// --

SEC_CODE void
Audio_BADD_Format( U32 packet, U8 *channels, U32 *bytes )
{
	// BADD defines a 48-frame millisecond, with one extra frame for async endpoints.
	switch( packet )
	{
		case 48 * 2:
		case 49 * 2:
			*channels = 1;
			*bytes = 2;
			break;

		case 48 * 3:
		case 49 * 3:
			*channels = 1;
			*bytes = 3;
			break;

		case 48 * 4:
		case 49 * 4:
			*channels = 2;
			*bytes = 2;
			break;

		case 48 * 6:
		case 49 * 6:
			*channels = 2;
			*bytes = 3;
			break;

		default:
			*channels = 0;
			*bytes = 0;
			break;
	}
}

// --

SEC_CODE S32
Audio_BADD_Wake( struct AudioUnit *unit )
{
	// BADD defines 30 ms and 300 ms recovery in 50 us increments.
	const U8 delays[] = { 0x58, 0x02, 0x70, 0x17 };
	U8 entity;

	entity = ( unit->EndPoint & EPADR_Dir_Mask ) ? 11 : 10;

	return ( Audio_WakeDomain( unit, unit->BADDInterface, entity, 0x0200, delays, 2 ) );
}

// --
