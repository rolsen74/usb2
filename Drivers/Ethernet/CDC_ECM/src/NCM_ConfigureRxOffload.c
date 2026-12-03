
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_RX_UNKNOWN_COALESCING 0x01
#define NCM_RX_UNKNOWN_RSS 0x02

S32
NCM_SetRxOffload( struct devUnit *unit, U16 feature, U16 mask, const U8 *key )
{
	U8 data[2 + USB2_NCM_RSS_KEY_SIZE];
	U16 length;
	U16 interface;

	length = 2;
	interface = unit->unit_USBInterface->IFC_Num | NCM_RX_OFFLOAD_SELECTOR;

	CDC_Put16( data, mask );

	if ( feature == NCM_RX_OFFLOAD_RSS )
	{
		length = sizeof( data );

		if ( key )
		{
			memcpy( data + 2, key, USB2_NCM_RSS_KEY_SIZE );
		}
		else
		{
			memset( data + 2, 0, USB2_NCM_RSS_KEY_SIZE );
		}
	}

	return ( Wired_ControlRequest( unit, 0x21, NCM_SET_EXTENDED_FEATURE, feature, interface, data, length ) );
}

// --

static S32
NCM_ApplyRxOffload( struct devUnit *unit, U16 feature, U16 mask, const U8 *key )
{
	U8 data[2 + USB2_NCM_RSS_KEY_SIZE];
	U8 unknown;
	U16 interface;
	U16 length;
	S32 error;

	unknown = feature == NCM_RX_OFFLOAD_RSS ? NCM_RX_UNKNOWN_RSS : NCM_RX_UNKNOWN_COALESCING;

	error = NCM_SetRxOffload( unit, feature, mask, key );

	if ( ( error ) && ( error != USB2Err_Host_Stall ) )
	{
		interface = unit->unit_USBInterface->IFC_Num | NCM_RX_OFFLOAD_SELECTOR;
		length = feature == NCM_RX_OFFLOAD_RSS ? sizeof( data ) : 2;

		if ( ( ! Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_FEATURE, feature, interface, data, length ) ) &&
			( CDC_Get16( data ) == mask ) &&
			( ( feature != NCM_RX_OFFLOAD_RSS ) || ( ! mask ) || ( ! memcmp( data + 2, key, USB2_NCM_RSS_KEY_SIZE ) ) ) )
		{
			error = 0;
		}
		else
		{
			unit->unit_NCMRx.Unknown |= unknown;
		}
	}

	if ( ! error )
	{
		unit->unit_NCMRx.Unknown &= ~unknown;
	}

	return ( error );
}

// --

S32
NCM_IsRXOwner( const struct devUnit *unit, const struct IOSana2Req *request )
{
	return ( ( request->ios2_BufferManagement ) &&
		( ! __atomic_load_n( & unit->unit_NCMRx.Released, __ATOMIC_ACQUIRE ) ) &&
		( request->ios2_BufferManagement == __atomic_load_n( & unit->unit_NCMRx.Owner, __ATOMIC_ACQUIRE ) ) );
}

// --

void
NCM_SetRXOwner( struct devUnit *unit, PTR owner )
{
	if ( ( unit->unit_NCMExtended ) || ( unit->unit_NCMExternal ) )
	{
		__atomic_store_n( & unit->unit_NCMRx.Owner, owner, __ATOMIC_RELEASE );
	}
}

// --

void
NCM_ReleaseRXOwner( struct devUnit *unit, PTR owner )
{
	if ( ( owner ) && ( owner == __atomic_load_n( & unit->unit_NCMRx.Owner, __ATOMIC_RELAXED ) ) )
	{
		__atomic_store_n( & unit->unit_NCMRx.Owner, NULL, __ATOMIC_RELEASE );
		__atomic_store_n( & unit->unit_NCMRx.Released, TRUE, __ATOMIC_RELEASE );

		if ( unit->unit_AcceptIO )
		{
			IExec->Signal( unit->unit_BeginIOMsgPort->mp_SigTask, unit->unit_BeginIOMsgPortBit );
		}
	}
}

// --

void
NCM_ServiceRXOwner( struct devUnit *unit )
{
	struct NCMRxOffloads *rx;
	struct IOSana2Req *request;
	struct IOSana2Req *next;
	struct IONode *node;

	rx = & unit->unit_NCMRx;

	if ( ! __atomic_load_n( & rx->Released, __ATOMIC_ACQUIRE ) )
	{
		return;
	}

	rx->RawReader = FALSE;

	for( request = (PTR) IExec->GetHead( & unit->unit_RxList ); request; request = next )
	{
		next = (PTR) IExec->GetSucc( (PTR) request );

		if ( request->ios2_Req.io_Command == USB2_ETH_CMD_NCM_RX_FRAME )
		{
			IExec->Remove( (PTR) request );

			request->ios2_Req.io_Error = IOERR_ABORTED;

			ReplySanaRequest( unit, request );
		}
	}

	if ( ( rx->Coalesce ) || ( rx->RSS ) || ( rx->Unknown ) )
	{
		for( node = (PTR) IExec->GetHead( & unit->unit_USBBulkInActiveList ); node; node = (PTR) IExec->GetSucc( & node->Node ) )
		{
			if ( ! node->AbortError )
			{
				node->AbortError = S2ERR_OUTOFSERVICE;
				node->AbortWire = S2WERR_UNIT_OFFLINE;

				IExec->AbortIO( (PTR) node->USBRequest );
			}
		}
	}

	if ( ( ( rx->Coalesce ) || ( rx->Unknown & NCM_RX_UNKNOWN_COALESCING ) ) &&
		( ! NCM_ApplyRxOffload( unit, NCM_RX_OFFLOAD_COALESCE, 0, NULL ) ) )
	{
		rx->Coalesce = 0;
	}

	if ( ( ( rx->RSS ) || ( rx->Unknown & NCM_RX_UNKNOWN_RSS ) ) &&
		( ! NCM_ApplyRxOffload( unit, NCM_RX_OFFLOAD_RSS, 0, NULL ) ) )
	{
		rx->RSS = 0;
		rx->Queues = 0;
	}

	if ( ( ! rx->Coalesce ) && ( ! rx->RSS ) && ( ! rx->Unknown ) )
	{
		__atomic_store_n( & rx->Released, FALSE, __ATOMIC_RELEASE );

		Schedule_RxIOReq( unit );
	}
}

// --

S32
NCM_ConfigureRxOffload( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMRxOffloads config;
	struct NCMRxOffloads *rx;

	U16 feature;
	U16 mask;
	S32 error;

	rx = & unit->unit_NCMRx;

	if ( ! unit->unit_NCMExtended )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( config ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( & config, request->ios2_Data, sizeof( config ) );

	if ( ( config.Version != USB2_NCM_RX_VERSION ) || ( config.Operation > USB2_NCM_RX_SET_RSS ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	config.MaximumCoalescedSize = rx->MaximumCoalesced;

	if ( config.Operation == USB2_NCM_RX_GET_CAPABILITIES )
	{
		config.CoalesceMask = rx->CoalesceSupported;
		config.RSSMask = rx->RSSSupported;
		config.RSSQueues = rx->RSSSupported ? USB2_NCM_RSS_MAX_QUEUES : 0;
	}
	else if ( config.Operation == USB2_NCM_RX_GET_CONFIGURATION )
	{
		if ( rx->Unknown )
		{
			return ( S2ERR_BAD_STATE );
		}

		config.CoalesceMask = rx->Coalesce;
		config.RSSMask = rx->RSS;
		config.RSSQueues = rx->Queues;
	}
	else
	{
		if ( config.Operation == USB2_NCM_RX_SET_COALESCING )
		{
			if ( ( ! rx->CoalesceSupported ) || ( config.CoalesceMask & ~rx->CoalesceSupported ) )
			{
				return ( S2ERR_NOT_SUPPORTED );
			}

			feature = NCM_RX_OFFLOAD_COALESCE;
			mask = config.CoalesceMask;
		}
		else
		{
			if ( ( ! rx->RSSSupported ) || ( config.RSSMask & ~rx->RSSSupported ) )
			{
				return ( S2ERR_NOT_SUPPORTED );
			}

			if ( ( config.RSSMask ) && ( ( ! config.RSSQueues ) || ( config.RSSQueues > USB2_NCM_RSS_MAX_QUEUES ) ) )
			{
				return ( S2ERR_BAD_ARGUMENT );
			}

			feature = NCM_RX_OFFLOAD_RSS;
			mask = config.RSSMask;
		}

		if ( ( unit->unit_Online ) || ( IExec->GetHead( & unit->unit_USBBulkInActiveList ) ) ||
			( IExec->GetHead( & unit->unit_RxList ) ) || ( ! NCM_IsRXOwner( unit, request ) ) )
		{
			return ( S2ERR_BAD_STATE );
		}

		error = NCM_ApplyRxOffload( unit, feature, mask, config.RSSKey );

		if ( error )
		{
			return ( S2ERR_SOFTWARE );
		}

		if ( feature == NCM_RX_OFFLOAD_COALESCE )
		{
			rx->Coalesce = mask;
		}
		else
		{
			rx->RSS = mask;
			rx->Queues = mask ? config.RSSQueues : 0;
		}

		config.CoalesceMask = rx->Coalesce;
		config.RSSMask = rx->RSS;
		config.RSSQueues = rx->Queues;
	}

	memset( config.RSSKey, 0, sizeof( config.RSSKey ) );

	memcpy( request->ios2_Data, & config, sizeof( config ) );

	return ( S2ERR_NO_ERROR );
}

// --
