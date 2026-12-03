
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
CDC_ClassCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	S32 error;

	request->ios2_WireError = 0;

	switch( request->ios2_Req.io_Command )
	{
		case USB2_ETH_CMD_MBIM_STREAM:
		{
			if ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM )
			{
				return ( FALSE );
			}

			MBIM_StreamCommand( unit, request );

			return ( TRUE );
		}

		case USB2_ETH_CMD_ECM_CONTROL:
		{
			if ( ! CDC_ETHERNET( unit ) )
			{
				return ( FALSE );
			}

			error = ECM_ClassCommand( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_FEATURES:
		case USB2_ETH_CMD_NCM_TX_CAPABILITIES:
		{
			if ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM )
			{
				return ( FALSE );
			}

			error = request->ios2_Req.io_Command == USB2_ETH_CMD_NCM_FEATURES ?
				NCM_ClassCommand( unit, request ) : NCM_QueryTxCapabilities( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_WAKE_CONTROL:
		{
			if ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM )
			{
				return ( FALSE );
			}

			error = NCM_WakeControl( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_EXTERNAL:
		{
			if ( ! unit->unit_NCMExternal )
			{
				return ( FALSE );
			}

			error = NCM_ExternalCommand( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_PRESENCE:
		{
			if ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM )
			{
				return ( FALSE );
			}

			error = NCM_PresenceCommand( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_POWER:
		{
			if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM ) && ( unit->unit_CDCSubclass != CDC_SUBCLASS_ECM ) )
			{
				return ( FALSE );
			}

			error = CDC_PowerCommand( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_RX_OFFLOADS:
		case USB2_ETH_CMD_NCM_RX_FRAME:
		{
			if ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM )
			{
				return ( FALSE );
			}

			if ( request->ios2_Req.io_Command == USB2_ETH_CMD_NCM_RX_FRAME )
			{
				NCM_QueueRxFrame( unit, request );

				return ( TRUE );
			}

			error = NCM_ConfigureRxOffload( unit, request );
			break;
		}

		case USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM:
		case USB2_ETH_CMD_NCM_TX_TRANSPORT_CHECKSUM:
		case USB2_ETH_CMD_NCM_TX_SEGMENT:
		{
			if ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM )
			{
				return ( FALSE );
			}

			NCM_QueueOffload( unit, request );

			return ( TRUE );
		}

		default:
		{
			return ( FALSE );
		}
	}

	request->ios2_Req.io_Error = error;

	if ( ! error )
	{
		request->ios2_WireError = 0;
	}
	else if ( ! request->ios2_WireError )
	{
		request->ios2_WireError = S2WERR_GENERIC_ERROR;
	}

	ReplySanaRequest( unit, request );

	return ( TRUE );
}

// --
