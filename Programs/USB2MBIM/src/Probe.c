
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

// --

static const U8 BasicConnect[] =
{
	0xa2, 0x89, 0xcc, 0x33, 0xbc, 0xbb, 0x8b, 0x4f, 0xb6, 0xb0, 0x13, 0x3e, 0xc2, 0xaa, 0xe6, 0xdf
};

// --

static BOOL
ShowCapabilities( struct Session *session, U8 *buffer )
{
	U8 request[48];
	U32 length;

	memset( request, 0, sizeof( request ) );

	Put32( request + 12, 1 );

	memcpy( request + 20, BasicConnect, sizeof( BasicConnect ) );

	Put32( request + 36, 1 );

	if ( ! MBIM_Exchange( session, request, 3, sizeof( request ), 2 ) )
	{
		return ( FALSE );
	}

	length = MBIM_Response( session, buffer, 0x80000003U, 2 );

	if ( ( length < 112 ) || ( Get32( buffer + 12 ) != 1 ) || ( Get32( buffer + 16 ) ) ||
		( memcmp( buffer + 20, BasicConnect, sizeof( BasicConnect ) ) ) ||
		( Get32( buffer + 36 ) != 1 ) || ( Get32( buffer + 40 ) ) ||
		( Get32( buffer + 44 ) < 64 ) || ( Get32( buffer + 44 ) > length - 48 ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, cellular class $%08lx, data classes $%08lx, max sessions %lu\n",
		(U32) session->Interface, Get32( buffer + 52 ), Get32( buffer + 64 ), Get32( buffer + 76 ) );

	return ( TRUE );
}

// --

S32
MBIM_Probe( struct USB2_Interface *ifc )
{
	struct Session session;
	struct Message *msg;

	U8 request[16];
	U8 *buffer;
	BOOL opened;
	S32 result;

	memset( &session, 0, sizeof( session ) );

	session.Interface = ifc->IFC_Num;
	result = RETURN_FAIL;
	opened = FALSE;

	session.Size = MBIM_ControlSize( ifc );

	if ( session.Size < 64 )
	{
		return ( result );
	}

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
				if ( ShowCapabilities( &session, buffer ) )
				{
					result = RETURN_OK;
				}

				if ( ! MBIM_Exchange( &session, request, 2, 12, 3 ) ||
					( MBIM_Response( &session, buffer, 0x80000002U, 3 ) < 16 ) || ( Get32( buffer + 12 ) ) )
				{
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
