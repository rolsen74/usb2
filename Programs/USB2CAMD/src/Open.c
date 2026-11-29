
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bridge.h"

#include <stdio.h>

// --

#define CAMD_ENDPOINTS 30

struct CamdEndpoint
{
	U8 Address;
	U8 Cables;
};

// --

static void
PortName( struct CamdSession *session, struct USB2_Interface *ifc )
{
	struct USB2_PortPath path;

	U32 index;
	U32 used;

	if ( ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_PortPath, & path, sizeof( path ) ) == sizeof( path ) ) &&
		( path.Depth ) && ( path.Depth <= USB2_PORT_PATH_DEPTH ) )
	{
		used = snprintf( session->Name, sizeof( session->Name ), "usb2midi.%c%lx",
			path.IsPCI ? 'p' : 'n', (unsigned long) path.Controller );

		for( index = 0; index < path.Depth; index++ )
		{
			used += snprintf( session->Name + used, sizeof( session->Name ) - used, "-%u", (unsigned int) path.Ports[index] );
		}

		snprintf( session->Name + used, sizeof( session->Name ) - used, ".%lu", (unsigned long) ifc->IFC_Num );
	}
	else
	{
		snprintf( session->Name, sizeof( session->Name ), "usb2midi.id%08lx%08lx",
			(unsigned long) ( ifc->IFC_ID >> 32 ), (unsigned long) ( ifc->IFC_ID & 0xffffffff ) );
	}
}

// --

static struct CamdPipe *
OpenPipe( struct CamdSession *session, struct MsgPort *ioport, S32 signal, U32 ifnum, U8 address, U8 cables )
{
	struct CamdPipe *pipe;
	struct USB2_IORequest *io;

	char names[CAMD_CABLES][72];
	U32 index;
	BOOL input;

	pipe = AllocVecTags( sizeof( *pipe ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! pipe )
	{
		return ( NULL );
	}

	input = ( address & EPADR_Dir_In ) != 0;
	pipe->Address = address;
	pipe->CableCount = cables;

	pipe->EP = USB2_EPRes_ObtainTags( session->Reg, USB2Tag_EPRes_InterfaceNr, ifnum, USB2Tag_EPRes_EndPointNr, (U32) address,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_MsgPort, ioport,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

	if ( ( ! pipe->EP ) || ( pipe->EP->EndPointMax < MIDI_PACKET ) || ( pipe->EP->EndPointMax % MIDI_PACKET ) )
	{
		goto bailout;
	}

	io = pipe->EP->IORequests[0];
	io->io_Data = pipe->EP->Buffers[0];
	io->io_Command = input ? CMD_READ : CMD_WRITE;
	io->io_TimeOut = input ? 0 : 5000000U;
	io->io_AllowShortPackets = input;

	if ( input )
	{
		// Read one USB packet so an idle device can deliver short MIDI bursts.
		io->io_Length = pipe->EP->EndPointMax;

		pipe->Node = ICamd->CreateMidi( MIDI_Name, "USB2CAMD", TAG_END );
	}
	else
	{
		pipe->SysEx = AllocVecTags( CAMD_SYSEX_MAX, TAG_END );

		if ( ! pipe->SysEx )
		{
			goto bailout;
		}

		pipe->Node = ICamd->CreateMidi( MIDI_Name, "USB2CAMD", MIDI_RecvSignal, signal,
			MIDI_MsgQueue, 1024, MIDI_SysExSize, CAMD_SYSEX_MAX + 1, TAG_END );
	}

	if ( ! pipe->Node )
	{
		goto bailout;
	}

	for( index = 0; index < cables; index++ )
	{
		snprintf( names[index], sizeof( names[index] ), "%s.%u.%lu.%s", session->Name,
			(unsigned int) EPADR_Dir_Number( address ), (unsigned long) index, input ? "in" : "out" );

		pipe->Cables[index].Link = ICamd->AddMidiLink( pipe->Node, input ? MLTYPE_Sender : MLTYPE_Receiver,
			MLINK_Location, names[index], MLINK_PortID, index, TAG_END );

		if ( ! pipe->Cables[index].Link )
		{
			goto bailout;
		}
	}

	for( index = 0; index < cables; index++ )
	{
		Printf( "%s\n", names[index] );
	}

	return ( pipe );

bailout:
	Camd_ClosePipe( pipe );

	return ( NULL );
}

// --

static U32
ReadEndpoints( const U8 *desc, U32 remaining, struct CamdEndpoint *endpoints )
{
	U32 addresses;
	U32 count;
	U32 length;
	U32 bit;
	U8 address;
	U8 cables;

	addresses = 0;
	count = 0;
	address = 0;

	while( remaining >= 2 )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > remaining ) || ( desc[1] == DSCTYPE_Interface ) )
		{
			break;
		}

		if ( ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) && ( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk ) )
		{
			address = desc[2];
		}
		else
		{
			// The list of associated embedded jacks defines cable numbers in order.
			if ( ( address & EPADR_EndPoint_Mask ) && ( ! ( address & 0x70 ) ) &&
				( length >= 4 ) && ( desc[1] == 0x25 ) && ( desc[2] == 1 ) )
			{
				cables = desc[3];
				bit = 1UL << ( ( address & 15 ) | ( ( address & 0x80 ) >> 3 ) );

				if ( ( ! ( addresses & bit ) ) && ( cables ) && ( cables <= CAMD_CABLES ) &&
					( length >= 4U + cables ) )
				{
					addresses |= bit;
					endpoints[count].Address = address;
					endpoints[count].Cables = cables;
					count++;
				}
			}

			address = 0;
		}

		desc += length;
		remaining -= length;
	}

	return ( count );
}

// --

static U32
SelectSetting( const U8 *config, U32 size, U32 ifnum, U8 *alt, struct CamdEndpoint *endpoints )
{
	const U8 *setting;

	U32 count;

	while( ( setting = MIDI_FindSetting( config, size, ifnum, 1 ) ) )
	{
		*alt = setting[3];
		size -= ( setting - config ) + setting[0];
		config = setting + setting[0];

		count = ReadEndpoints( config, size, endpoints );

		if ( count )
		{
			return ( count );
		}
	}

	return ( 0 );
}

// --

struct CamdSession *
Camd_Open( struct USB2_Interface *ifc, struct MsgPort *ioport, S32 signal )
{
	struct CamdSession *session;
	struct CamdPipe *pipe;
	struct CamdEndpoint endpoints[CAMD_ENDPOINTS];

	U8 *config;
	U32 size;
	U32 count;
	U32 index;
	U8 alt;

	config = MIDI_LoadConfig( ifc, & size );

	if ( ! config )
	{
		return ( NULL );
	}

	count = SelectSetting( config, size, ifc->IFC_Num, & alt, endpoints );

	FreeVec( config );

	if ( ! count )
	{
		return ( NULL );
	}

	session = AllocVecTags( sizeof( *session ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! session )
	{
		return ( NULL );
	}

	session->ID = ifc->IFC_ID;

	PortName( session, ifc );

	session->Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, & ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2CAMD MIDI streaming", TAG_END );

	if ( ! session->Reg )
	{
		FPrintf( ErrorOutput(), "USB2CAMD could not claim %s.\n", session->Name );

		goto bailout;
	}

	if ( ! USB2_Ifc_SetAlt( session->Reg, ifc, alt ) )
	{
		FPrintf( ErrorOutput(), "USB2CAMD could not select the MIDI setting for %s.\n", session->Name );

		goto bailout;
	}

	for( index = 0; index < count; index++ )
	{
		pipe = OpenPipe( session, ioport, signal, ifc->IFC_Num, endpoints[index].Address, endpoints[index].Cables );

		if ( pipe )
		{
			pipe->Next = session->Pipes;
			session->Pipes = pipe;
		}
		else
		{
			FPrintf( ErrorOutput(), "USB2CAMD could not open %s endpoint %02lx.\n",
				session->Name, (U32) endpoints[index].Address );
		}
	}

	if ( session->Pipes )
	{
		return ( session );
	}

	FPrintf( ErrorOutput(), "USB2CAMD found no usable MIDI endpoints for %s.\n", session->Name );

bailout:
	Camd_Close( session );

	return ( NULL );
}

// --
