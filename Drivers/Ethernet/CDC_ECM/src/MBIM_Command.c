
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

// --

static const U8 BasicConnect[16] =
{
	0xa2, 0x89, 0xcc, 0x33, 0xbc, 0xbb, 0x8b, 0x4f, 0xb6, 0xb0, 0x13, 0x3e, 0xc2, 0xaa, 0xe6, 0xdf
};

// --

void
MBIM_HandleIndication( struct devUnit *unit, const U8 *reply, U32 length )
{
	if ( ( length >= MBIM_INDICATE_HEADER + 36 ) && ( CDC_Get32( reply ) == MBIM_INDICATE ) &&
		( CDC_Get32( reply + 12 ) == 1 ) && ( ! CDC_Get32( reply + 16 ) ) &&
		( ! memcmp( reply + 20, BasicConnect, sizeof( BasicConnect ) ) ) &&
		( CDC_Get32( reply + 36 ) == MBIM_CID_CONNECT ) &&
		( CDC_Get32( reply + 40 ) >= 36 ) && ( CDC_Get32( reply + 40 ) <= length - 44 ) &&
		( ! CDC_Get32( reply + 44 ) ) && ( CDC_Get32( reply + 48 ) == MBIM_DEACTIVATED ) )
	{
		unit->unit_ECMLink = FALSE;

		MBIM_Unpublish( unit );
	}
}

// --

U32
MBIM_BasicCommand( struct devUnit *unit, U32 cid, S32 set, const U8 *data, U16 size, U32 timeout )
{
	U8 request[48 + MBIM_CONNECT_INFO_MAX];
	const U8 *reply;
	U32 length;
	U32 payload;
	U32 status;

	if ( size > MBIM_CONNECT_INFO_MAX )
	{
		return ( 0 );
	}

	memset( request, 0, 48 );

	CDC_Put32( request + 12, 1 );

	memcpy( request + 20, BasicConnect, sizeof( BasicConnect ) );

	CDC_Put32( request + 36, cid );

	CDC_Put32( request + 40, set );

	CDC_Put32( request + 44, size );

	if ( size )
	{
		memcpy( request + 48, data, size );
	}

	length = MBIM_Exchange( unit, MBIM_COMMAND, request, 48 + size, timeout );

	if ( ( cid == MBIM_CID_CONNECT ) && ( set ) )
	{
		MBIM_ClearSecret( request, 48 + size );
	}

	reply = unit->unit_MBIMReply;

	if ( ( length < 48 ) || ( CDC_Get32( reply + 12 ) != 1 ) || ( CDC_Get32( reply + 16 ) ) ||
		( memcmp( reply + 20, BasicConnect, sizeof( BasicConnect ) ) ) || ( CDC_Get32( reply + 36 ) != cid ) )
	{
		return ( 0 );
	}

	status = CDC_Get32( reply + 40 );
	payload = CDC_Get32( reply + 44 );

	if ( status )
	{
		IExec->DebugPrintF( "USB2 MBIM: command %lu returned status %lu\n", cid, status );

		return ( 0 );
	}

	return ( ( payload == length - 48 ) ? payload : 0 );
}

// --
