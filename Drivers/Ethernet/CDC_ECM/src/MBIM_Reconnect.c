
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

S32
MBIM_Reconnect( struct devUnit *unit )
{
	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM )
	{
		return ( TRUE );
	}

	if ( ( ! unit->unit_MBIMOpened ) || ( ! unit->unit_ECMNotify ) )
	{
		return ( FALSE );
	}

	MBIM_CancelStreamControl( unit, S2WERR_UNIT_OFFLINE );

	MBIM_CancelRecovery( unit );

	CDC_StopNotify( unit );

	if ( unit->unit_ECMLink )
	{
		return ( TRUE );
	}

	if ( ! MBIM_ActivateSession( unit, MBIM_NETWORK_TIMEOUT ) )
	{
		return ( FALSE );
	}

	MBIM_Publish( unit );

	return ( TRUE );
}

// --

void
MBIM_CancelRecovery( struct devUnit *unit )
{
	struct MBIMRecovery *recovery;

	recovery = &unit->unit_MBIMRecovery;

	if ( ( recovery->ID ) && ( ! recovery->ReplyLength ) )
	{
		MBIM_SendHostError( unit, recovery->ID, recovery->Error ? recovery->Error : MBIM_ERROR_CANCEL );
	}

	memset( recovery, 0, sizeof( *recovery ) );
}

// --

static U32
RecoveryRemaining( struct MBIMRecovery *recovery )
{
	U32 limit;
	U32 remaining;

	limit = ( ( recovery->Step == MBIM_RECOVERY_ATTACH ) || ( recovery->Step == MBIM_RECOVERY_ACTIVATE ) ) ?
		MBIM_NETWORK_TIMEOUT : MBIM_TIMEOUT;

	remaining = MBIM_Remaining( recovery->Started, limit );

	if ( recovery->Assembly.Next )
	{
		remaining = MIN( remaining, MBIM_Remaining( recovery->LastFragment, MBIM_FRAGMENT_TIMEOUT ) );
	}

	return ( remaining );
}

// --

U32
MBIM_RecoveryReadBudget( struct devUnit *unit, U32 limit )
{
	struct MBIMRecovery *recovery;

	U32 remaining;

	recovery = &unit->unit_MBIMRecovery;

	if ( ( recovery->ID ) && ( ! recovery->Error ) && ( ! recovery->ReplyLength ) )
	{
		remaining = RecoveryRemaining( recovery );

		if ( remaining )
		{
			limit = MIN( limit, remaining );
		}
	}

	return ( limit );
}

// --

void
MBIM_CollectReply( struct devUnit *unit, struct MBIMRecovery *recovery, const U8 *fragment, U32 length, U32 remaining )
{
	S32 result;

	if ( ( ! recovery->ID ) || ( recovery->Error ) || ( recovery->ReplyLength ) ||
		( length < 12 ) || ( CDC_Get32( fragment + 8 ) != recovery->ID ) )
	{
		return;
	}

	if ( CDC_Get32( fragment ) == MBIM_FUNCTION_ERROR )
	{
		if ( ( length == 16 ) && ( CDC_Get32( fragment + 4 ) == 16 ) )
		{
			recovery->ID = 0;
			recovery->Error = MBIM_ERROR_CANCEL;
		}
		else
		{
			recovery->Error = MBIM_ERROR_LENGTH;
		}

		return;
	}

	if ( CDC_Get32( fragment ) != ( MBIM_COMMAND | MBIM_DONE ) )
	{
		return;
	}

	if ( ! remaining )
	{
		recovery->Error = recovery->Assembly.Next ? MBIM_ERROR_TIMEOUT_FRAGMENT : MBIM_ERROR_CANCEL;

		return;
	}

	result = MBIM_Assemble( &recovery->Assembly, unit->unit_MBIMReply, MBIM_LOGICAL_BUFFER,
		fragment, length, unit->unit_MBIMControlSize, MBIM_COMMAND_HEADER );

	if ( result < 0 )
	{
		recovery->Error = -result;
	}
	else
	{
		recovery->ReplyLength = result;

		recovery->LastFragment = MBIM_Now();
	}
}

// --

void
MBIM_RecoveryResponse( struct devUnit *unit, const U8 *fragment, U32 length )
{
	struct MBIMRecovery *recovery;

	recovery = &unit->unit_MBIMRecovery;

	if ( recovery->ID )
	{
		MBIM_CollectReply( unit, recovery, fragment, length, RecoveryRemaining( recovery ) );
	}
}

// --

static U32
RecoveryCID( enum MBIMRecoveryStep step )
{
	switch( step )
	{
		case MBIM_RECOVERY_CHECK_ATTACH:
		case MBIM_RECOVERY_ATTACH:
		{
			return ( MBIM_CID_PACKET_SERVICE );
		}

		case MBIM_RECOVERY_IP_CONFIG:
		{
			return ( MBIM_CID_IP_CONFIGURATION );
		}

		default:
		{
			return ( MBIM_CID_CONNECT );
		}
	}

}

// --

static void
RecoverySend( struct devUnit *unit, enum MBIMRecoveryStep step )
{
	struct MBIMRecovery *recovery;

	U8 request[MBIM_COMMAND_HEADER + MBIM_CONNECT_INFO_MAX];
	U8 payload[MBIM_CONNECT_INFO_MAX];
	U32 size;
	U32 bytes;
	S32 set;

	size = 0;
	set = FALSE;
	recovery = &unit->unit_MBIMRecovery;

	memset( recovery, 0, sizeof( *recovery ) );

	recovery->Step = step;

	memset( payload, 0, MBIM_IP_INFO_SIZE );

	switch( step )
	{
		case MBIM_RECOVERY_ATTACH:
		{
			size = 4;
			set = TRUE;
			break;
		}

		case MBIM_RECOVERY_DEACTIVATE:
		case MBIM_RECOVERY_ACTIVATE:
		{
			size = MBIM_BuildConnect( unit, step == MBIM_RECOVERY_ACTIVATE, payload );
			set = TRUE;

			if ( ! size )
			{
				recovery->Error = MBIM_ERROR_CANCEL;

				return;
			}

			if ( step == MBIM_RECOVERY_ACTIVATE )
			{
				unit->unit_MBIMActivationSent = TRUE;
			}

			break;
		}

		case MBIM_RECOVERY_IP_CONFIG:
		{
			size = MBIM_IP_INFO_SIZE;
			break;
		}

		default:
		{
			break;
		}
	}

	bytes = MBIM_EncodeBasic( request, RecoveryCID( step ), set, payload, size );

	recovery->Started = MBIM_Now();

	recovery->ID = MBIM_BeginExchange( unit, MBIM_COMMAND, request, bytes, recovery->Started, 1000000U );
	recovery->Error = recovery->ID ? 0 : MBIM_ERROR_CANCEL;

	if ( step == MBIM_RECOVERY_ACTIVATE )
	{
		MBIM_ClearSecret( request, bytes );

		MBIM_ClearSecret( payload, size );
	}
}

// --

static enum MBIMRecoveryStep
RecoveryAdvance( struct devUnit *unit )
{
	struct MBIMRecovery *recovery;

	const U8 *info;
	U32 length;

	recovery = &unit->unit_MBIMRecovery;
	info = unit->unit_MBIMReply + MBIM_COMMAND_HEADER;

	length = MBIM_BasicResult( unit, RecoveryCID( recovery->Step ), recovery->ReplyLength );

	switch( recovery->Step )
	{
		case MBIM_RECOVERY_DEACTIVATE:
		{
			if ( ( length >= 36 ) && ( ! CDC_Get32( info ) ) && ( CDC_Get32( info + 4 ) == MBIM_DEACTIVATED ) )
			{
				unit->unit_MBIMActivationSent = FALSE;
			}

			return ( MBIM_RECOVERY_CHECK_ATTACH );
		}

		case MBIM_RECOVERY_CHECK_ATTACH:
		{
			return ( ( length >= 8 ) && ( CDC_Get32( info + 4 ) == MBIM_ATTACHED ) ?
				MBIM_RECOVERY_ACTIVATE : MBIM_RECOVERY_ATTACH );
		}

		case MBIM_RECOVERY_ATTACH:
		{
			if ( ( length >= 8 ) && ( CDC_Get32( info + 4 ) == MBIM_ATTACHED ) )
			{
				return ( MBIM_RECOVERY_ACTIVATE );
			}

			break;
		}

		case MBIM_RECOVERY_ACTIVATE:
		{
			if ( ( length >= 36 ) && ( ! CDC_Get32( info ) ) && ( CDC_Get32( info + 4 ) == MBIM_ACTIVATED ) )
			{
				return ( MBIM_RECOVERY_IP_CONFIG );
			}

			break;
		}

		case MBIM_RECOVERY_IP_CONFIG:
		{
			if ( MBIM_ApplyIPConfig( unit, info, length ) )
			{
				unit->unit_ECMLink = TRUE;
				unit->unit_MBIMConfigChanged = TRUE;
			}

			break;
		}

		default:
		{
			break;
		}
	}

	return ( MBIM_RECOVERY_IDLE );
}

// --

static void
RecoveryPoll( struct devUnit *unit )
{
	struct MBIMRecovery *recovery;
	enum MBIMRecoveryStep next;

	U64 now;

	recovery = &unit->unit_MBIMRecovery;

	now = MBIM_Now();

	if ( ! recovery->Step )
	{
		if ( ( unit->unit_MBIMRetryTime ) && ( now - unit->unit_MBIMRetryTime >= 10000000U ) )
		{
			RecoverySend( unit, unit->unit_MBIMActivationSent ? MBIM_RECOVERY_DEACTIVATE : MBIM_RECOVERY_CHECK_ATTACH );
		}

		return;
	}

	if ( ( ! recovery->Error ) && ( ! recovery->ReplyLength ) && ( ! RecoveryRemaining( recovery ) ) )
	{
		recovery->Error = recovery->Assembly.Next ? MBIM_ERROR_TIMEOUT_FRAGMENT : MBIM_ERROR_CANCEL;
	}

	if ( recovery->Error )
	{
		next = recovery->Step == MBIM_RECOVERY_DEACTIVATE ? MBIM_RECOVERY_CHECK_ATTACH : MBIM_RECOVERY_IDLE;

		MBIM_CancelRecovery( unit );

		unit->unit_MBIMRetryTime = now;

		if ( next )
		{
			RecoverySend( unit, next );
		}

		return;
	}

	if ( recovery->ReplyLength )
	{
		next = RecoveryAdvance( unit );

		if ( next )
		{
			RecoverySend( unit, next );
		}
		else
		{
			memset( recovery, 0, sizeof( *recovery ) );

			unit->unit_MBIMRetryTime = now;
		}
	}
}

// --

void
MBIM_UpdateLink( struct devUnit *unit )
{
	if ( ( ! unit->unit_MBIMOpened ) || ( ! unit->unit_Running ) )
	{
		return;
	}

	MBIM_StreamPoll( unit );

	if ( ( ! unit->unit_MBIMStreamControl ) && ( unit->unit_Online ) &&
		( ! unit->unit_ECMLink ) && ( ! unit->unit_LinkUp ) )
	{
		RecoveryPoll( unit );
	}
	else if ( unit->unit_MBIMRecovery.Step )
	{
		MBIM_CancelRecovery( unit );
	}

	if ( unit->unit_ECMLink )
	{
		unit->unit_MBIMRetryTime = 0;

		if ( unit->unit_MBIMConfigChanged )
		{
			MBIM_Publish( unit );

			SignalSanaEvent( unit, S2EVENT_CONFIGCHANGED );
		}
		else if ( ( unit->unit_MBIMPublishRetryTime ) &&
			( MBIM_Now() - unit->unit_MBIMPublishRetryTime >= 10000000U ) )
		{
			MBIM_Publish( unit );

			if ( ! unit->unit_MBIMPublishRetryTime )
			{
				SignalSanaEvent( unit, S2EVENT_CONFIGCHANGED );
			}
		}
	}
	else if ( ( unit->unit_MBIMPublished ) && ( unit->unit_MBIMPublishRetryTime ) &&
		( MBIM_Now() - unit->unit_MBIMPublishRetryTime >= 10000000U ) )
	{
		MBIM_Unpublish( unit );
	}
}

// --
