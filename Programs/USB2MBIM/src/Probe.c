
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

// --

#define MBIM_CID_DEVICE_CAPS 1U
#define MBIM_CID_RADIO_STATE 3U
#define MBIM_COMMAND_HEADER 48U

// --

static const U8 BasicConnect[] =
{
	0xa2, 0x89, 0xcc, 0x33, 0xbc, 0xbb, 0x8b, 0x4f, 0xb6, 0xb0, 0x13, 0x3e, 0xc2, 0xaa, 0xe6, 0xdf
};

// --

static U32
BasicQuery( struct Session *session, U8 *buffer, U32 cid )
{
	U8 request[MBIM_COMMAND_HEADER];
	U32 length;

	memset( request, 0, sizeof( request ) );

	Put32( request + 12, 1 );

	memcpy( request + 20, BasicConnect, sizeof( BasicConnect ) );

	Put32( request + 36, cid );

	if ( ! MBIM_Exchange( session, request, 3, sizeof( request ), 2 ) )
	{
		return ( 0 );
	}

	length = MBIM_Response( session, buffer, 0x80000003U, 2 );

	if ( ( length < MBIM_COMMAND_HEADER ) || ( Get32( buffer + 12 ) != 1 ) || ( Get32( buffer + 16 ) ) ||
		( memcmp( buffer + 20, BasicConnect, sizeof( BasicConnect ) ) ) ||
		( Get32( buffer + 36 ) != cid ) || ( Get32( buffer + 40 ) ) ||
		( Get32( buffer + 44 ) > length - MBIM_COMMAND_HEADER ) )
	{
		return ( 0 );
	}

	return ( length );
}

// --

static BOOL
ShowCapabilities( struct Session *session, U8 *buffer )
{
	if ( ( ! BasicQuery( session, buffer, MBIM_CID_DEVICE_CAPS ) ) || ( Get32( buffer + 44 ) < 64 ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, cellular class $%08lx, data classes $%08lx, max sessions %lu\n",
		(U32) session->Interface, Get32( buffer + 52 ), Get32( buffer + 64 ), Get32( buffer + 76 ) );

	return ( TRUE );
}

// --

static BOOL
ShowRadioState( struct Session *session, U8 *buffer )
{
	U32 hardware;
	U32 software;
	U32 length;

	length = BasicQuery( session, buffer, MBIM_CID_RADIO_STATE );

	if ( ( length != MBIM_COMMAND_HEADER + 8 ) || ( Get32( buffer + 44 ) != 8 ) )
	{
		return ( FALSE );
	}

	hardware = Get32( buffer + MBIM_COMMAND_HEADER );

	software = Get32( buffer + MBIM_COMMAND_HEADER + 4 );

	if ( ( hardware > 1 ) || ( software > 1 ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, hardware radio %s, software radio %s\n",
		(U32) session->Interface, hardware ? "on" : "off", software ? "on" : "off" );

	return ( TRUE );
}

// --

S32
MBIM_Probe( struct USB2_Interface *ifc, U16 size, BOOL radio_state )
{
	struct Session session;
	struct Message *msg;

	U8 request[16];
	U8 *buffer;
	BOOL opened;
	S32 result;

	memset( &session, 0, sizeof( session ) );

	session.Interface = ifc->IFC_Num;
	session.Size = size;
	result = RETURN_FAIL;

	buffer = AllocVecTags( session.Size, TAG_END );

	if ( ! buffer )
	{
		return ( result );
	}

	session.Registration = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2MBIM", TAG_END );

	if ( session.Registration )
	{
		session.Notify = USB2_EPRes_ObtainTags( session.Registration, USB2Tag_EPRes_InterfaceNr, session.Interface,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
			USB2Tag_EPRes_AllowShortPackets, TRUE, USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

		if ( session.Notify )
		{
			Put32( request + 12, session.Size );

			opened = ( MBIM_Exchange( &session, request, 1, sizeof( request ), 1 ) &&
				( MBIM_Response( &session, buffer, 0x80000001U, 1 ) >= 16 ) && ( ! Get32( buffer + 12 ) ) );

			if ( opened )
			{
				if ( radio_state ? ShowRadioState( &session, buffer ) : ShowCapabilities( &session, buffer ) )
				{
					result = RETURN_OK;
				}

				if ( ! MBIM_Exchange( &session, request, 2, 12, 3 ) ||
					( MBIM_Response( &session, buffer, 0x80000002U, 3 ) < 16 ) || ( Get32( buffer + 12 ) ) )
				{
					FPrintf( ErrorOutput(), "Could not confirm closure of the MBIM control session.\n" );

					result = RETURN_FAIL;
				}
			}

			USB2_EPRes_Release( session.Notify );
		}

		while( ( msg = GetMsg( session.Registration->Stack_MsgPort ) ) )
		{
			ReplyMsg( msg );
		}

		USB2_Reg_Unregister( session.Registration );
	}

	FreeVec( buffer );

	return ( result );
}

// --
