
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"
#include <devices/timer.h>
#include <string.h>

// --

#define UMP_STREAM_SIZE 16U
#define UMP_STREAM_COMPLETE 0xf0
#define UMP_STREAM_CONFIG_NOTIFICATION 0x06
#define UMP_FUNCTION_BLOCK_DISCOVERY 0x10
#define UMP_FUNCTION_BLOCK_INFO 0x11
#define UMP_FUNCTION_BLOCK_NAME 0x12
#define MIDI_DISCOVERY_TIMEOUT_SECONDS 5U

// Endpoint Discovery entries follow the endpoint filter bit order.
static const char *const DiscoveryNames[] =
{
	[MIDI_DISCOVER_INFO] = "Endpoint Info",
	[MIDI_DISCOVER_IDENTITY] = "Device Identity",
	[MIDI_DISCOVER_NAME] = "Endpoint Name",
	[MIDI_DISCOVER_PRODUCT_ID] = "Product Instance ID",
	[MIDI_DISCOVER_STREAM_CONFIG] = "Stream Configuration",
	[MIDI_DISCOVER_FUNCTION_BLOCK] = "Function Block Info",
	[MIDI_DISCOVER_FUNCTION_BLOCK_NAME] = "Function Block Name"
};

// --

static BOOL
Stopped( struct USB2_Register *reg, struct TimeRequest *timer, BOOL *detached )
{
	*detached |= MIDI_Detached( reg );

	return ( ( *detached ) || ( CheckIO( &timer->Request ) ) || ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) );
}

// --

static BOOL
TransferDiscovery( struct USB2_Register *reg, struct USB2_EPResource *resource, struct TimeRequest *timer, BOOL *detached )
{
	struct USB2_IORequest *io;

	U32 mask;
	U32 signals;
	S32 error;
	BOOL stopped;

	if ( Stopped( reg, timer, detached ) )
	{
		return ( FALSE );
	}

	io = resource->IORequests[0];
	mask = resource->MsgPortBit | ( 1UL << timer->Request.io_Message.mn_ReplyPort->mp_SigBit ) |
		reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C;
	stopped = FALSE;

	SendIO( (PTR) io );

	while( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( mask );

		stopped = Stopped( reg, timer, detached ) || ( signals & SIGBREAKF_CTRL_C );

		if ( stopped )
		{
			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	*detached |= error == USB2Err_Device_Detached;

	return ( ( ! error ) && ( ! stopped ) && ( ! Stopped( reg, timer, detached ) ) );
}

// --

static BOOL
ValidFunctionBlock( const U8 *info, U8 block )
{
	U8 first;
	U8 count;
	U8 midi1;

	first = info[4];
	count = info[5];
	midi1 = ( info[3] >> 2 ) & 3;

	return ( ( ( info[2] & 0x7f ) == block ) && ( info[3] & 3 ) &&
		( first < 16 ) && ( count > 0 ) && ( first + count <= 16 ) &&
		( midi1 < 3 ) && ( ( ! midi1 ) || ( count == 1 ) ) );
}

// --

static BOOL
ReadEndpoint( struct USB2_Register *reg, struct USB2_EPResource *in, struct TimeRequest *timer,
	U8 *packet, struct MIDIEndpointName *name, enum MIDIDiscovery kind, U8 block, BOOL *detached )
{
	struct USB2_IORequest *io;
	enum MIDINameResult result;

	U8 *buffer;
	U32 offset;
	U32 used;
	U32 length;
	U32 chunk;
	U8 status;

	io = in->IORequests[0];
	buffer = in->Buffers[0];
	io->io_Command = CMD_READ;
	io->io_Data = buffer;
	io->io_Length = in->EndPointMax;
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = 0;
	used = 0;
	length = MIDI_PACKET;
	status = kind == MIDI_DISCOVER_STREAM_CONFIG ? UMP_STREAM_CONFIG_NOTIFICATION :
		kind == MIDI_DISCOVER_FUNCTION_BLOCK ? UMP_FUNCTION_BLOCK_INFO : kind;

	while( TransferDiscovery( reg, in, timer, detached ) )
	{
		if ( io->io_Actual > io->io_Length )
		{
			break;
		}

		offset = 0;

		while ( offset < io->io_Actual )
		{
			chunk = length - used;

			if ( chunk > io->io_Actual - offset )
			{
				chunk = io->io_Actual - offset;
			}

			memcpy( packet + used, buffer + offset, chunk );

			used += chunk;
			offset += chunk;

			if ( ( used == length ) && ( length == MIDI_PACKET ) )
			{
				length = MIDI_UMPSize( packet[3] );
			}

			if ( used == length )
			{
				if ( ( length == UMP_STREAM_SIZE ) && ( ( packet[3] & 0xf3 ) == UMP_STREAM_COMPLETE ) &&
					( ( ( ( kind == MIDI_DISCOVER_NAME ) || ( kind == MIDI_DISCOVER_PRODUCT_ID ) ) && ( packet[2] == kind ) ) ||
					  ( ( kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ) && ( packet[2] == UMP_FUNCTION_BLOCK_NAME ) &&
					    ( packet[1] == block ) ) ) )
				{
					MIDI_SwapWords( packet, UMP_STREAM_SIZE );

					result = MIDI_AppendEndpointText( name, packet, kind );

					if ( result != MIDI_NAME_MORE )
					{
						return ( ( result == MIDI_NAME_COMPLETE ) && ( ! Stopped( reg, timer, detached ) ) );
					}
				}
				else if ( ( length == UMP_STREAM_SIZE ) &&
					( packet[3] == UMP_STREAM_COMPLETE ) && ( packet[2] == status ) )
				{
					MIDI_SwapWords( packet, UMP_STREAM_SIZE );

					if ( ( kind == MIDI_DISCOVER_IDENTITY ) ||
						( ( kind == MIDI_DISCOVER_INFO ) && ( packet[2] ) && ( ( packet[4] & 0x7f ) <= 32 ) ) ||
						( ( kind == MIDI_DISCOVER_STREAM_CONFIG ) && ( ( packet[2] == 1 ) || ( packet[2] == 2 ) ) ) ||
						( ( kind == MIDI_DISCOVER_FUNCTION_BLOCK ) && ( ValidFunctionBlock( packet, block ) ) ) )
					{
						return ( ! Stopped( reg, timer, detached ) );
					}
				}

				used = 0;
				length = MIDI_PACKET;
			}
		}
	}

	return ( FALSE );
}

// --

static S32
Discover( struct USB2_Register *reg, struct USB2_EPResource *out, struct USB2_EPResource *in,
	U8 *info, struct MIDIEndpointName *name, enum MIDIDiscovery kind, U8 block, BOOL *detached )
{
	struct MsgPort *port;
	struct TimeRequest *timer;
	struct USB2_IORequest *io;

	U8 request[UMP_STREAM_SIZE];
	S32 result;

	result = RETURN_FAIL;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( result );
	}

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! timer )
	{
		goto free_port;
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) timer, 0 ) )
	{
		goto free_timer;
	}

	io = out->IORequests[0];
	io->io_Command = CMD_WRITE;
	io->io_Data = out->Buffers[0];
	io->io_Length = sizeof( request );
	io->io_TimeOut = 0;

	memset( request, 0, sizeof( request ) );

	request[0] = UMP_STREAM_COMPLETE;

	if ( ( kind == MIDI_DISCOVER_FUNCTION_BLOCK ) || ( kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ) )
	{
		request[1] = UMP_FUNCTION_BLOCK_DISCOVERY;
		request[2] = block;
		request[3] = kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ? 2 : 1;
	}
	else
	{
		request[2] = 1;
		request[3] = 1;
		request[7] = 1U << ( kind - 1 );
	}

	memcpy( io->io_Data, request, sizeof( request ) );

	MIDI_SwapWords( io->io_Data, sizeof( request ) );

	timer->Request.io_Command = TR_ADDREQUEST;
	timer->Time.Seconds = MIDI_DISCOVERY_TIMEOUT_SECONDS;
	timer->Time.Microseconds = 0;

	SendIO( &timer->Request );

	if ( ( TransferDiscovery( reg, out, timer, detached ) ) && ( io->io_Actual == sizeof( request ) ) &&
		( ReadEndpoint( reg, in, timer, info, name, kind, block, detached ) ) )
	{
		result = RETURN_OK;
	}
	else
	{
		if ( *detached )
		{
			FPrintf( ErrorOutput(), "USB MIDI device disconnected.\n" );
		}
		else
		{
			FPrintf( ErrorOutput(), "Could not read MIDI %s.\n", DiscoveryNames[kind] );
		}
	}

	if ( ! CheckIO( &timer->Request ) )
	{
		AbortIO( &timer->Request );
	}

	WaitIO( &timer->Request );

	CloseDevice( &timer->Request );

free_timer:
	FreeSysObject( ASOT_IOREQUEST, timer );

free_port:
	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --

static void
ShowEndpointInfo( const U8 *info )
{
	Printf( "UMP version %lu.%lu, %lu %s Function Blocks\n", (U32) info[2], (U32) info[3],
		(U32) ( info[4] & 0x7f ), ( info[4] & 0x80 ) ? "static" : "dynamic" );

	Printf( "MIDI 1.0: %s, MIDI 2.0: %s, JR timestamp receive: %s, transmit: %s\n",
		( info[6] & 1 ) ? "yes" : "no", ( info[6] & 2 ) ? "yes" : "no",
		( info[7] & 2 ) ? "yes" : "no", ( info[7] & 1 ) ? "yes" : "no" );
}

// --

static void
ShowStreamConfiguration( const U8 *info )
{
	Printf( "UMP Stream Configuration, MIDI %s, JR timestamp receive: %s, transmit: %s\n",
		info[2] == 1 ? "1.0" : "2.0", ( info[3] & 2 ) ? "on" : "off", ( info[3] & 1 ) ? "on" : "off" );
}

// --

static void
ShowDeviceIdentity( const U8 *info )
{
	Printf( "UMP Device Identity\n" );

	Printf( "Manufacturer SysEx ID %02lx %02lx %02lx, family %02lx %02lx, model %02lx %02lx\n",
		(U32) ( info[5] & 0x7f ), (U32) ( info[6] & 0x7f ), (U32) ( info[7] & 0x7f ),
		(U32) ( info[8] & 0x7f ), (U32) ( info[9] & 0x7f ), (U32) ( info[10] & 0x7f ), (U32) ( info[11] & 0x7f ) );

	Printf( "Software revision %02lx %02lx %02lx %02lx\n",
		(U32) ( info[12] & 0x7f ), (U32) ( info[13] & 0x7f ), (U32) ( info[14] & 0x7f ), (U32) ( info[15] & 0x7f ) );
}

// --

static void
ShowFunctionBlock( const U8 *info )
{
	static const char * const directions[] = { "", "input", "output", "bidirectional" };

	Printf( "UMP Function Block %lu, %s, %s\n", (U32) ( info[2] & 0x7f ),
		( info[2] & 0x80 ) ? "active" : "inactive", directions[info[3] & 3] );

	Printf( "First group %lu, groups spanned %lu\n", (U32) info[4], (U32) info[5] );
}

// --

static struct USB2_EPResource *
OpenEndpoint( struct USB2_Register *reg, U32 interface, U8 address, U8 type )
{
	return ( USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, interface,
		USB2Tag_EPRes_EPType, (U32) type, USB2Tag_EPRes_EPDirection, (U32) ( address & EPADR_Dir_In ),
		USB2Tag_EPRes_EndPointNr, (U32) address, USB2Tag_EPRes_BufferSize, MIDI_BUFFER, TAG_END ) );
}

// --

S32
MIDI_EndpointDiscover( struct USB2_Interface *ifc, U8 alt, U8 outAddress, U8 inAddress, enum MIDIDiscovery kind, U8 block )
{
	struct USB2_Register *reg;
	struct USB2_Interface *live;
	struct USB2_EPResource *out;
	struct USB2_EPResource *in;
	struct MIDIEndpointName name;

	U8 info[UMP_STREAM_SIZE];
	S32 result;
	BOOL detached;
	U8 outType;
	U8 inType;
	U8 previous;

	if ( ( kind < MIDI_DISCOVER_INFO ) || ( kind > MIDI_DISCOVER_FUNCTION_BLOCK_NAME ) ||
		( ( kind >= MIDI_DISCOVER_FUNCTION_BLOCK ) && ( block > 31 ) ) )
	{
		return ( RETURN_FAIL );
	}

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc->IFC_ID,
		USB2Tag_Reg_Title, kind == MIDI_DISCOVER_NAME ? "USB2MIDI endpoint name" :
		kind == MIDI_DISCOVER_PRODUCT_ID ? "USB2MIDI product instance ID" :
		kind == MIDI_DISCOVER_IDENTITY ? "USB2MIDI device identity" :
		kind == MIDI_DISCOVER_STREAM_CONFIG ? "USB2MIDI stream configuration" :
		kind == MIDI_DISCOVER_FUNCTION_BLOCK ? "USB2MIDI function block info" :
		kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ? "USB2MIDI function block name" : "USB2MIDI endpoint info", TAG_END );

	if ( ! reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the MIDI streaming interface.\n" );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;
	detached = FALSE;
	name.Length = 0;

	if ( ! MIDI_CheckEndpointPair( ifc, reg, alt, outAddress, inAddress, &outType, &inType ) )
	{
		FPrintf( ErrorOutput(), "Choose endpoints sharing a bidirectional Group Terminal Block.\n" );

		goto bailout;
	}

	if ( ! MIDI_ReadInterface( reg->Res_Control, ifc->IFC_Num, REQCODE_Get_Interface, 0, &previous, 1 ) )
	{
		FPrintf( ErrorOutput(), "Could not read the current MIDI alternate setting.\n" );

		goto bailout;
	}

	live = MIDI_LiveInterface( ifc );

	if ( ( ! live ) || ( ( previous != alt ) && ( ! USB2_Ifc_SetAlt( reg, live, alt ) ) ) )
	{
		FPrintf( ErrorOutput(), "Could not select MIDI alternate setting %lu.\n", (U32) alt );

		goto bailout;
	}

	out = OpenEndpoint( reg, ifc->IFC_Num, outAddress, outType );
	in = NULL;

	if ( out )
	{
		in = OpenEndpoint( reg, ifc->IFC_Num, inAddress, inType );
	}

	if ( ( out ) && ( in ) && ( out->EndPointMax >= MIDI_PACKET ) &&
		( ( out->EndPointMax >= UMP_STREAM_SIZE ) || ( ! ( out->EndPointMax % MIDI_PACKET ) ) ) &&
		( out->BufferSize >= UMP_STREAM_SIZE ) &&
		( in->EndPointMax >= MIDI_PACKET ) && ( in->EndPointMax <= in->BufferSize ) )
	{
		result = Discover( reg, out, in, info, &name, kind, block, &detached );
	}
	else
	{
		FPrintf( ErrorOutput(), "Could not open the selected MIDI endpoints for discovery.\n" );
	}

	if ( in )
	{
		USB2_EPRes_Release( in );
	}

	if ( out )
	{
		USB2_EPRes_Release( out );
	}

	detached |= MIDI_Detached( reg );

	if ( ( ! detached ) && ( previous != alt ) && ( ! USB2_Ifc_SetAlt( reg, live, previous ) ) )
	{
		FPrintf( ErrorOutput(), "Could not restore MIDI alternate setting %lu.\n", (U32) previous );

		result = RETURN_FAIL;
	}

	if ( detached )
	{
		result = RETURN_FAIL;
	}

bailout:
	if ( MIDI_Detached( reg ) )
	{
		result = RETURN_FAIL;
	}

	USB2_Reg_Unregister( reg );

	if ( result == RETURN_OK )
	{
		if ( ( kind == MIDI_DISCOVER_NAME ) || ( kind == MIDI_DISCOVER_PRODUCT_ID ) || ( kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ) )
		{
			MIDI_ShowEndpointText( &name, DiscoveryNames[kind] );
		}
		else if ( kind == MIDI_DISCOVER_IDENTITY )
		{
			ShowDeviceIdentity( info );
		}
		else if ( kind == MIDI_DISCOVER_STREAM_CONFIG )
		{
			ShowStreamConfiguration( info );
		}
		else if ( kind == MIDI_DISCOVER_FUNCTION_BLOCK )
		{
			ShowFunctionBlock( info );
		}
		else
		{
			ShowEndpointInfo( info );
		}
	}

	return ( result );
}

// --
