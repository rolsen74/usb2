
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
#define UMP_ENDPOINT_INFO 1U
#define MIDI_INFO_TIMEOUT_SECONDS 5U

// --

static BOOL
Stopped( struct USB2_Register *reg, struct TimeRequest *timer, BOOL *detached )
{
	*detached |= MIDI_Detached( reg );

	return ( ( *detached ) || ( CheckIO( &timer->Request ) ) || ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) );
}

// --

static BOOL
TransferInfo( struct USB2_Register *reg, struct USB2_EPResource *resource, struct TimeRequest *timer, BOOL *detached )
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
ReadEndpointInfo( struct USB2_Register *reg, struct USB2_EPResource *in, struct TimeRequest *timer, U8 *info, BOOL *detached )
{
	struct USB2_IORequest *io;

	U8 *buffer;
	U32 offset;
	U32 used;
	U32 length;

	io = in->IORequests[0];
	buffer = in->Buffers[0];
	io->io_Command = CMD_READ;
	io->io_Data = buffer;
	io->io_Length = in->EndPointMax;
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = 0;
	used = 0;
	length = 0;

	while( TransferInfo( reg, in, timer, detached ) )
	{
		if ( ( io->io_Actual > io->io_Length ) || ( io->io_Actual % MIDI_PACKET ) )
		{
			break;
		}

		for ( offset = 0 ; offset < io->io_Actual ; offset += MIDI_PACKET )
		{
			if ( ! used )
			{
				length = MIDI_UMPSize( buffer[offset + 3] );
			}

			memcpy( info + used, buffer + offset, MIDI_PACKET );

			used += MIDI_PACKET;

			if ( used == length )
			{
				if ( ( length == UMP_STREAM_SIZE ) && ( info[3] == UMP_STREAM_COMPLETE ) && ( info[2] == UMP_ENDPOINT_INFO ) )
				{
					MIDI_SwapWords( info, UMP_STREAM_SIZE );

					if ( ( info[2] ) && ( ( info[4] & 0x7f ) <= 32 ) )
					{
						return ( ! Stopped( reg, timer, detached ) );
					}
				}

				used = 0;
			}
		}
	}

	return ( FALSE );
}

// --

static S32
Discover( struct USB2_Register *reg, struct USB2_EPResource *out, struct USB2_EPResource *in, BOOL *detached )
{
	struct MsgPort *port;
	struct TimeRequest *timer;
	struct USB2_IORequest *io;

	static const U8 request[UMP_STREAM_SIZE] = { UMP_STREAM_COMPLETE, 0, 1, 1, 0, 0, 0, UMP_ENDPOINT_INFO };
	U8 info[UMP_STREAM_SIZE];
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

	memcpy( io->io_Data, request, sizeof( request ) );

	MIDI_SwapWords( io->io_Data, sizeof( request ) );

	timer->Request.io_Command = TR_ADDREQUEST;
	timer->Time.Seconds = MIDI_INFO_TIMEOUT_SECONDS;
	timer->Time.Microseconds = 0;

	SendIO( &timer->Request );

	if ( ( TransferInfo( reg, out, timer, detached ) ) && ( io->io_Actual == sizeof( request ) ) &&
		( ReadEndpointInfo( reg, in, timer, info, detached ) ) )
	{
		Printf( "UMP version %lu.%lu, %lu %s Function Blocks\n", (U32) info[2], (U32) info[3],
			(U32) ( info[4] & 0x7f ), ( info[4] & 0x80 ) ? "static" : "dynamic" );

		Printf( "MIDI 1.0: %s, MIDI 2.0: %s, JR timestamp receive: %s, transmit: %s\n",
			( info[6] & 1 ) ? "yes" : "no", ( info[6] & 2 ) ? "yes" : "no",
			( info[7] & 2 ) ? "yes" : "no", ( info[7] & 1 ) ? "yes" : "no" );

		result = RETURN_OK;
	}
	else
	{
		FPrintf( ErrorOutput(), *detached ? "USB MIDI device disconnected.\n" : "Could not read MIDI Endpoint Info.\n" );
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

static struct USB2_EPResource *
OpenEndpoint( struct USB2_Register *reg, U32 interface, U8 address, U8 type )
{
	return ( USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, interface,
		USB2Tag_EPRes_EPType, (U32) type, USB2Tag_EPRes_EPDirection, (U32) ( address & EPADR_Dir_In ),
		USB2Tag_EPRes_EndPointNr, (U32) address, USB2Tag_EPRes_BufferSize, MIDI_BUFFER, TAG_END ) );
}

// --

S32
MIDI_EndpointInfo( struct USB2_Interface *ifc, U8 alt, U8 outAddress, U8 inAddress )
{
	struct USB2_Register *reg;
	struct USB2_Interface *live;
	struct USB2_EPResource *out;
	struct USB2_EPResource *in;

	S32 result;
	BOOL detached;
	U8 outType;
	U8 inType;
	U8 previous;

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2MIDI endpoint info", TAG_END );

	if ( ! reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the MIDI streaming interface.\n" );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;
	detached = FALSE;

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
		( ! ( out->EndPointMax % MIDI_PACKET ) ) && ( out->BufferSize >= UMP_STREAM_SIZE ) &&
		( in->EndPointMax >= MIDI_PACKET ) && ( in->EndPointMax <= in->BufferSize ) )
	{
		result = Discover( reg, out, in, &detached );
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

	return ( result );
}

// --
