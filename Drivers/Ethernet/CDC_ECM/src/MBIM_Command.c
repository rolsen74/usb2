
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
	U32 payload;
	U32 cid;
	U32 session;

	if ( ( length < MBIM_INDICATE_HEADER ) || ( CDC_Get32( reply ) != MBIM_INDICATE ) ||
		( CDC_Get32( reply + 12 ) != 1 ) || ( CDC_Get32( reply + 16 ) ) ||
		( memcmp( reply + 20, BasicConnect, sizeof( BasicConnect ) ) ) )
	{
		return;
	}

	payload = CDC_Get32( reply + 40 );

	if ( payload != length - MBIM_INDICATE_HEADER )
	{
		return;
	}

	cid = CDC_Get32( reply + 36 );

	if ( ( cid == MBIM_CID_CONNECT ) && ( payload >= 36 ) && ( CDC_Get32( reply + 48 ) == MBIM_DEACTIVATED ) )
	{
		session = CDC_Get32( reply + 44 );

		if ( session )
		{
			if ( session <= 255 )
			{
				MBIM_StreamDeactivated( unit, session );
			}

			return;
		}
	}

	if ( ( cid == MBIM_CID_CONNECT ) && ( payload >= 36 ) &&
		( ! CDC_Get32( reply + 44 ) ) && ( CDC_Get32( reply + 48 ) == MBIM_DEACTIVATED ) )
	{
		if ( unit->unit_ECMLink )
		{
			unit->unit_MBIMActivationSent = FALSE;
			unit->unit_MBIMRetryTime = MBIM_Now();
		}

		if ( unit->unit_MBIMRecovery.Step == MBIM_RECOVERY_IP_CONFIG )
		{
			unit->unit_MBIMActivationSent = FALSE;
			unit->unit_MBIMRecovery.Error = MBIM_ERROR_CANCEL;
		}

		unit->unit_ECMLink = FALSE;

		MBIM_Unpublish( unit );
	}
	else if ( ( cid == MBIM_CID_IP_CONFIGURATION ) && ( unit->unit_ECMLink ) )
	{
		if ( payload >= MBIM_IP_INFO_SIZE )
		{
			session = CDC_Get32( reply + MBIM_INDICATE_HEADER );

			if ( ! session )
			{
				MBIM_ApplyIPConfig( unit, reply + MBIM_INDICATE_HEADER, payload );
			}
			else if ( session <= 255 )
			{
				MBIM_StreamIPChanged( unit, session, reply + MBIM_INDICATE_HEADER, payload );
			}
		}
	}
}

// --

U16
MBIM_EncodeService( U8 *request, const U8 *service, U32 cid, S32 set, const U8 *data, U16 size )
{
	if ( size > MBIM_CONNECT_INFO_MAX )
	{
		return ( 0 );
	}

	memset( request, 0, 48 );

	CDC_Put32( request + 12, 1 );

	memcpy( request + 20, service ? service : BasicConnect, 16 );

	CDC_Put32( request + 36, cid );

	CDC_Put32( request + 40, set );

	CDC_Put32( request + 44, size );

	if ( size )
	{
		memcpy( request + 48, data, size );
	}

	return ( MBIM_COMMAND_HEADER + size );
}

// --

U16
MBIM_EncodeBasic( U8 *request, U32 cid, S32 set, const U8 *data, U16 size )
{
	return ( MBIM_EncodeService( request, NULL, cid, set, data, size ) );
}

// --

S32
MBIM_ServiceResult( struct devUnit *unit, const U8 *service, U32 cid, U32 length, ULONG *status, U32 *payload )
{
	const U8 *reply;

	reply = unit->unit_MBIMReply;

	if ( ( length < MBIM_COMMAND_HEADER ) || ( CDC_Get32( reply + 12 ) != 1 ) ||
		( CDC_Get32( reply + 16 ) ) || ( memcmp( reply + 20, service ? service : BasicConnect, 16 ) ) ||
		( CDC_Get32( reply + 36 ) != cid ) || ( CDC_Get32( reply + 44 ) != length - MBIM_COMMAND_HEADER ) )
	{
		return ( FALSE );
	}

	*status = CDC_Get32( reply + 40 );
	*payload = length - MBIM_COMMAND_HEADER;

	return ( TRUE );
}

// --

U32
MBIM_BasicResult( struct devUnit *unit, U32 cid, U32 length )
{
	const U8 *reply;
	U32 payload;
	U32 status;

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

U32
MBIM_BasicCommand( struct devUnit *unit, U32 cid, S32 set, const U8 *data, U16 size, U32 timeout )
{
	U8 request[MBIM_COMMAND_HEADER + MBIM_CONNECT_INFO_MAX];
	U16 bytes;
	U32 length;

	bytes = MBIM_EncodeBasic( request, cid, set, data, size );

	if ( ! bytes )
	{
		return ( 0 );
	}

	length = MBIM_Exchange( unit, MBIM_COMMAND, request, bytes, timeout );

	if ( ( cid == MBIM_CID_CONNECT ) && ( set ) )
	{
		MBIM_ClearSecret( request, bytes );
	}

	return ( MBIM_BasicResult( unit, cid, length ) );
}

// --
