
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"

// --

#define ETH_EVENTS ( SANA2_COMMON_EVENTS | S2EVENT_CONFIGCHANGED | S2EVENT_CONNECT | S2EVENT_DISCONNECT )

// --

SEC_CODE void
PCIEth_Signal( struct PCIEthBase *base, U32 events )
{
	Sana2_SignalEventWithReply( &base->Events, events, PCIEth_Reply, base );
}

// --

SEC_CODE void
PCIEth_Flush( struct PCIEthBase *base, S8 error, U32 wire )
{
	Sana2_AbortPendingWithReply( &base->Reads, NULL, NULL, error, wire, PCIEth_Reply, base );

	Sana2_AbortPendingWithReply( &base->Writes, NULL, NULL, error, wire, PCIEth_Reply, base );
}

// --

SEC_CODE void
PCIEth_Offline( struct PCIEthBase *base )
{
	struct IOSana2Req *transmit;

	U32 events;

	if ( ! base->Online )
	{
		return;
	}

	Controller_Stop( base );

	if ( ! PCIEth_DisableDMA( base ) )
	{
		// Keep the DMA region pinned if the bridge will not revoke bus mastering.
		base->Fault = TRUE;

		PCIEth_Signal( base, S2EVENT_ERROR | S2EVENT_HARDWARE );
	}

	events = S2EVENT_OFFLINE;

	if ( base->Link )
	{
		events |= S2EVENT_DISCONNECT;
	}

	base->Online = FALSE;
	base->Link = FALSE;
	transmit = base->Transmit;
	base->Transmit = NULL;

	if ( transmit )
	{
		transmit->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
		transmit->ios2_WireError = S2WERR_UNIT_OFFLINE;

		PCIEth_Reply( base, transmit );
	}

	PCIEth_Flush( base, S2ERR_OUTOFSERVICE, S2WERR_UNIT_OFFLINE );

	PCIEth_Signal( base, events );
}

// --

static BOOL
Online( struct PCIEthBase *base, struct IOSana2Req *request, U32 events )
{
	static const struct Sana2DeviceStats empty = { 0 };

	if ( ( base->Fault ) || ( ! Controller_Start( base ) ) )
	{
		Controller_Stop( base );

		if ( ! PCIEth_DisableDMA( base ) )
		{
			base->Fault = TRUE;
		}

		request->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
		request->ios2_WireError = S2WERR_UNIT_OFFLINE;

		PCIEth_Signal( base, S2EVENT_ERROR | S2EVENT_HARDWARE );

		return ( FALSE );
	}

	if ( ! ( events & S2EVENT_CONFIGCHANGED ) )
	{
		IExec->CopyMem( &empty, &base->Stats, sizeof( empty ) );
	}

	base->Online = TRUE;

	base->Link = Controller_Link( base );

	base->Timer->GetSysTime( &base->Stats.LastStart );

	if ( base->Link )
	{
		events |= S2EVENT_CONNECT;
	}

	PCIEth_Signal( base, events | S2EVENT_ONLINE );

	return ( TRUE );
}

// --

static void
Configure( struct PCIEthBase *base, struct IOSana2Req *request )
{
	U8 previous[ETH_ADDR_BYTES];

	if ( ! PCIEth_ValidAddress( request->ios2_SrcAddr ) )
	{
		request->ios2_Req.io_Error = S2ERR_BAD_ADDRESS;
		request->ios2_WireError = S2WERR_SRC_ADDRESS;

		return;
	}

	if ( base->Configured )
	{
		request->ios2_Req.io_Error = S2ERR_BAD_STATE;
		request->ios2_WireError = S2WERR_IS_CONFIGURED;

		return;
	}

	IExec->CopyMem( base->Address, previous, ETH_ADDR_BYTES );

	IExec->CopyMem( request->ios2_SrcAddr, base->Address, ETH_ADDR_BYTES );

	if ( Online( base, request, S2EVENT_CONFIGCHANGED ) )
	{
		base->Configured = TRUE;
		base->Stats.Reconfigurations++;
	}
	else
	{
		IExec->CopyMem( previous, base->Address, ETH_ADDR_BYTES );
	}
}

// --

static void
DeviceQuery( struct IOSana2Req *request )
{
	struct Sana2DeviceQuery *query;

	U32 bytes;

	static const struct Sana2DeviceQuery info =
	{
		.AddrFieldSize = ETH_ADDR_BYTES * 8,
		.MTU = ETH_PAYLOAD_BYTES,
		.BPS = PCI_ETH_BPS,
		.HardwareType = S2WireType_Ethernet,
		.RawMTU = ETH_FRAME_BYTES
	};

	query = request->ios2_StatData;

	if ( ( ! query ) || ( query->SizeAvailable < offsetof( struct Sana2DeviceQuery, AddrFieldSize ) ) )
	{
		request->ios2_Req.io_Error = S2ERR_BAD_ARGUMENT;
		request->ios2_WireError = query ? S2WERR_BAD_STATDATA : S2WERR_NULL_POINTER;

		return;
	}

	bytes = query->SizeAvailable;

	if ( bytes > sizeof( info ) )
	{
		bytes = sizeof( info );
	}

	query->SizeSupplied = bytes;

	IExec->CopyMem( &info.DevQueryFormat, &query->DevQueryFormat,
		bytes - offsetof( struct Sana2DeviceQuery, DevQueryFormat ) );
}

// --

SEC_CODE void
PCIEth_Dispatch( struct PCIEthBase *base, struct IOSana2Req *request )
{
	struct PCIEthOpener *opener;

	U32 events;
	U32 command;

	if ( PCIEth_Cancelled( base, request ) )
	{
		PCIEth_Reply( base, request );

		return;
	}

	opener = request->ios2_BufferManagement;
	command = request->ios2_Req.io_Command;
	request->ios2_Req.io_Error = 0;

	if ( command != S2_ONEVENT )
	{
		request->ios2_WireError = 0;
	}

	switch( command )
	{
		case CMD_READ:
		case S2_READORPHAN:
		case CMD_WRITE:
		case S2_BROADCAST:
		case S2_MULTICAST:
			if ( ! base->Online )
			{
				request->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
				request->ios2_WireError = S2WERR_UNIT_OFFLINE;

				break;
			}

			if ( ( command == CMD_READ ) || ( command == S2_READORPHAN ) )
			{
				if ( ( ! opener->CopyHook ) && ( ! opener->CopyTo ) )
				{
					request->ios2_Req.io_Error = S2ERR_BAD_ARGUMENT;
					request->ios2_WireError = S2WERR_FUNCTIONS_MISSING;

					break;
				}

				IExec->AddTail( &base->Reads, (PTR) request );
			}
			else
			{
				if ( ( ! opener->CopyHook ) && ( ! opener->CopyFrom ) )
				{
					request->ios2_Req.io_Error = S2ERR_BAD_ARGUMENT;
					request->ios2_WireError = S2WERR_FUNCTIONS_MISSING;

					break;
				}

				IExec->AddTail( &base->Writes, (PTR) request );
			}

			opener->PacketStarted = TRUE;

			return;

		case CMD_FLUSH:
			PCIEth_Flush( base, IOERR_ABORTED, S2WERR_GENERIC_ERROR );
			break;

		case S2_DEVICEQUERY:
			DeviceQuery( request );
			break;

		case S2_GETSTATIONADDRESS:
			IExec->CopyMem( base->Address, request->ios2_SrcAddr, ETH_ADDR_BYTES );

			IExec->CopyMem( base->FactoryAddress, request->ios2_DstAddr, ETH_ADDR_BYTES );
			break;

		case S2_CONFIGINTERFACE:
			Configure( base, request );
			break;

		case S2_ONLINE:
			if ( ! base->Configured )
			{
				request->ios2_Req.io_Error = S2ERR_BAD_STATE;
				request->ios2_WireError = S2WERR_NOT_CONFIGURED;
			}
			else if ( base->Online )
			{
				request->ios2_Req.io_Error = S2ERR_BAD_STATE;
				request->ios2_WireError = S2WERR_UNIT_ONLINE;
			}
			else
			{
				Online( base, request, 0 );
			}

			break;

		case S2_OFFLINE:
			PCIEth_Offline( base );

			if ( base->Fault )
			{
				request->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
				request->ios2_WireError = S2WERR_GENERIC_ERROR;
			}

			break;

		case S2_ONEVENT:
			events = base->Online ? S2EVENT_ONLINE : S2EVENT_OFFLINE;
			if ( Sana2_QueueEvent( &base->Events, request, events, ETH_EVENTS ) )
			{
				return;
			}

			break;

		case S2_ADDMULTICASTADDRESS:
		case S2_DELMULTICASTADDRESS:
			Sana2_MulticastAddress( &base->Multicast, request, S2WERR_MULTICAST_FULL );
			break;

		case S2_ADDMULTICASTADDRESSES:
		case S2_DELMULTICASTADDRESSES:
			Sana2_MulticastRange( &base->Multicast, request );
			break;

		case S2_TRACKTYPE:
		case S2_UNTRACKTYPE:
		case S2_GETTYPESTATS:
			Sana2_TrackType( &base->Types, request );
			break;

		case S2_GETGLOBALSTATS:
			Sana2_GetGlobalStats( request, &base->Stats );
			break;

		case S2_GETSPECIALSTATS:
			Sana2_GetSpecialStats( request, NULL );
			break;

		case S2_SANA2HOOK:
			if ( opener->PacketStarted )
			{
				request->ios2_Req.io_Error = IOERR_UNITBUSY;
			}
			else
			{
				Sana2_SetCopyHook( request, &opener->CopyHook, FALSE );
			}

			break;

		default:
			request->ios2_Req.io_Error = IOERR_NOCMD;
			break;
	}

	PCIEth_Reply( base, request );
}

// --
