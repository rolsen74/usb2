
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

S32
AV_Capture( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U32 alternate, U32 packets, U8 *output, U32 capacity, U32 *actual )
{
	static const struct AVRequest empty;

	struct AVRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( interface > 255 ) || ( ! alternate ) || ( alternate > 255 ) ||
		( ! packets ) || ( packets > USB2_AV_MAX_CAPTURE_PACKETS ) || ( ! output ) || ( ! capacity ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.StreamInterface = interface;
	request.Alternate = alternate;
	request.Packets = packets;
	request.Output = output;
	request.Capacity = capacity;

	result = AV_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
