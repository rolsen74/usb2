
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include "SDR.h"

// --

U8
SDR_ReceiverEndpoint ( struct USB2_Register * reg )
{
	U8 * config;
	U8 endpoint;
	U32 size;

	if ( ( USB2_Attr_Get ( reg->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof ( size ) ) != sizeof ( size ) )
		 || ( size < sizeof ( struct USB2_Config_Desc ) ) || ( size > 65535 ) )
	{
		Printf ( "Could not read the RTL2832U configuration size.\n" );

		return ( 0 );
	}

	config = AllocVecTags ( size, TAG_END );

	if ( ! config )
	{
		Printf ( "Could not allocate the USB descriptor buffer.\n" );

		return ( 0 );
	}

	endpoint = 0;

	if ( USB2_Attr_Get ( reg->FKT_ID, USB2Tag_Attr_ConfigDesc, config, size ) != size )
	{
		Printf ( "Could not read the RTL2832U configuration descriptors.\n" );
	}
	else
	{
		endpoint = SDR_FindBulkIn ( config, size, 0 );

		if ( ! endpoint )
		{
			Printf ( "RTL2832U interface 0 alternate 0 has no usable Bulk IN endpoint.\n" );
		}
	}

	FreeVec ( config );

	return ( endpoint );
}

// --
