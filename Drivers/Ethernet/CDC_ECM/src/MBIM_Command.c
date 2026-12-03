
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

static U32
ReadMessage( struct devUnit *unit )
{
	struct USB2_IORequest *io;

	U32 actual;
	U32 length;
	U8 short_packets;

	io = unit->unit_USBControlIOReq;
	short_packets = io->io_AllowShortPackets;
	io->io_AllowShortPackets = TRUE;

	Wired_ControlRequest( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		1, 0, unit->unit_USBInterface->IFC_Num, unit->unit_MBIMReply, unit->unit_MBIMControlSize );

	io->io_AllowShortPackets = short_packets;
	actual = io->io_Actual;

	if ( ( io->io_Error ) || ( actual < 12 ) || ( actual > unit->unit_MBIMControlSize ) )
	{
		return ( 0 );
	}

	length = CDC_Get32( unit->unit_MBIMReply + 4 );

	return ( ( length >= 12 && length <= actual ) ? length : 0 );
}

// --

static void
HandleIndication( struct devUnit *unit, U32 length )
{
	const U8 *reply;

	reply = unit->unit_MBIMReply;

	if ( ( length >= 52 ) && ( CDC_Get32( reply ) == MBIM_INDICATE ) &&
		( CDC_Get32( reply + 12 ) == 1 ) && ( ! CDC_Get32( reply + 16 ) ) &&
		( ! memcmp( reply + 20, BasicConnect, sizeof( BasicConnect ) ) ) &&
		( CDC_Get32( reply + 36 ) == MBIM_CID_CONNECT ) &&
		( CDC_Get32( reply + 40 ) >= 8 ) && ( CDC_Get32( reply + 40 ) <= length - 44 ) &&
		( ! CDC_Get32( reply + 44 ) ) && ( CDC_Get32( reply + 48 ) == MBIM_DEACTIVATED ) )
	{
		unit->unit_ECMLink = FALSE;

		MBIM_Unpublish( unit );
	}
}

// --

void
MBIM_Status( struct devUnit *unit )
{
	U32 length;

	length = ReadMessage( unit );

	HandleIndication( unit, length );
}

// --

U32
MBIM_Exchange( struct devUnit *unit, U32 type, U8 *request, U16 size, U32 timeout )
{
	struct USB2_EPResource *notify;
	struct USB2_IORequest *io;

	const U8 *event;
	U32 id;
	U32 length;
	U32 attempt;

	id = ++unit->unit_MBIMTransaction;
	notify = unit->unit_ECMNotify;
	io = notify->IORequests[0];
	event = notify->Buffers[0];

	CDC_Put32( request, type );

	CDC_Put32( request + 4, size );

	CDC_Put32( request + 8, id );

	if ( Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0, 0, unit->unit_USBInterface->IFC_Num, request, size ) )
	{
		return ( 0 );
	}

	for( attempt = 0; attempt < 16; attempt++ )
	{
		io->io_Command = CMD_READ;
		io->io_Data = notify->Buffers[0];
		io->io_Length = notify->EndPointMax;
		io->io_TimeOut = timeout;

		if ( IExec->DoIO( (PTR) io ) )
		{
			break;
		}

		if ( ( io->io_Actual < 8 ) || ( CDC_Get32( event ) != 0x01a1 ) ||
			( CDC_Get32( event + 4 ) != unit->unit_USBInterface->IFC_Num ) )
		{
			continue;
		}

		length = ReadMessage( unit );

		if ( ! length )
		{
			break;
		}

		if ( ( CDC_Get32( unit->unit_MBIMReply ) == ( type | MBIM_DONE ) ) &&
			( CDC_Get32( unit->unit_MBIMReply + 8 ) == id ) )
		{
			return ( length );
		}

		if ( ( CDC_Get32( unit->unit_MBIMReply ) == MBIM_FUNCTION_ERROR ) &&
			( CDC_Get32( unit->unit_MBIMReply + 8 ) == id ) )
		{
			break;
		}

		HandleIndication( unit, length );
	}

	return ( 0 );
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

	if ( ( size > MBIM_CONNECT_INFO_MAX ) || ( size + 48 > unit->unit_MBIMControlSize ) )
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

	return ( ( payload <= length - 48 ) ? payload : 0 );
}

// --
