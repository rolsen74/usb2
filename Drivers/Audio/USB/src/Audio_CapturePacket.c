
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE U32
Audio_CapturePacket( struct AudioUnit *unit, U8 *data, U32 bytes, U32 frame )
{
	U32 flags;
	U32 stride;
	U32 control;
	U32 input;
	U32 output;
	U32 byte;

	if ( ! frame )
	{
		return ( USB2_ISO_PACKET_ERROR );
	}

	if ( ( ! unit->ControlBytes ) || ( ! bytes ) )
	{
		return ( bytes % frame ? USB2_ISO_PACKET_ERROR : bytes );
	}

	// Higher-level auxiliary protocols require their own header handlers.
	if ( ( bytes < 4 ) || ( data[1] ) || ( data[2] ) || ( data[3] ) || ( data[0] & ~6U ) )
	{
		return ( USB2_ISO_PACKET_ERROR );
	}

	flags = data[0];
	control = ( flags & 4 ) ? unit->ControlBytes : 0;
	stride = control + ( ( flags & 2 ) ? frame : 0 );

	if ( ( ! stride ) || ( ( bytes - 4 ) % stride ) )
	{
		return ( ( ! stride && bytes == 4 ) ? 0 : USB2_ISO_PACKET_ERROR );
	}

	if ( ! ( flags & 2 ) )
	{
		return ( 0 );
	}

	output = 0;

	for( input = 4 + control; input < bytes; input += stride )
	{
		for( byte = 0; byte < frame; byte++ )
		{
			data[output++] = data[input + byte];
		}
	}

	return ( output );
}

// --
