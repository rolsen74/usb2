
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

// --

U16
MBIM_ControlSize( struct USB2_Interface *ifc, BOOL native_only )
{
	U8 *buffer;
	U8 *desc;
	U32 size;
	U16 limit;
	BOOL active;

	if ( ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) ||
		( size < 9 ) || ( size > 65535 ) )
	{
		return ( 0 );
	}

	buffer = AllocVecTags( size, TAG_END );

	if ( ! buffer )
	{
		return ( 0 );
	}

	limit = 0;
	active = FALSE;

	if ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigDesc, buffer, size ) == size )
	{
		for( desc = buffer; ( size >= 2 ) && ( desc[0] >= 2 ) && ( desc[0] <= size ); desc += desc[0] )
		{
			if ( ( desc[1] == DSCTYPE_Interface ) && ( desc[0] >= 9 ) )
			{
				active = ( desc[2] == ifc->IFC_Num ) && ( desc[5] == USBCLASS_CDC_Control ) &&
					( desc[6] == MBIM_SUBCLASS ) && ( ! desc[7] ) && ( ( ! native_only ) || ( ! desc[3] ) );
			}
			else if ( ( active ) && ( desc[0] >= 12 ) && ( desc[1] == 0x24 ) && ( desc[2] == 0x1b ) )
			{
				limit = desc[5] | ( (U16) desc[6] << 8 );
				break;
			}

			size -= desc[0];
		}
	}

	FreeVec( buffer );

	return ( ( limit > MBIM_BUFFER ) ? MBIM_BUFFER : limit );
}

// --

static U32
Control( struct Session *session, U8 *data, U16 size, BOOL read )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;

	resource = session->Registration->Res_Control;
	io = resource->IORequests[0];
	setup = resource->SetupData;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = read ? 1 : 0;
	setup->Value = 0;
	setup->Index = LE_SWAP16( session->Interface );
	setup->Length = LE_SWAP16( size );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = size;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_AllowShortPackets = read;
	io->io_TimeOut = 3000000;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( ( error ) || ( io->io_Actual > size ) )
	{
		return ( 0 );
	}

	return ( io->io_Actual );
}

// --

U32
MBIM_Response( struct Session *session, U8 *buffer, U32 type, U32 transaction )
{
	struct USB2_IORequest *io;

	const U8 *notify;
	U32 actual;
	U32 declared;
	U32 attempt;

	io = session->Notify->IORequests[0];
	notify = session->Notify->Buffers[0];

	for( attempt = 0; attempt < 8; attempt++ )
	{
		io->io_Command = CMD_READ;
		io->io_Data = session->Notify->Buffers[0];
		io->io_Length = session->Notify->EndPointMax;
		io->io_TimeOut = 2000000;

		if ( DoIO( (PTR) io ) )
		{
			break;
		}

		if ( ( io->io_Actual < 8 ) || ( notify[0] != 0xa1 ) || ( notify[1] != 1 ) ||
			( notify[4] != session->Interface ) || ( notify[5] ) )
		{
			continue;
		}

		actual = Control( session, buffer, session->Size, TRUE );

		if ( actual < 12 )
		{
			break;
		}

		if ( ( Get32( buffer ) != type ) || ( Get32( buffer + 8 ) != transaction ) )
		{
			continue;
		}

		declared = Get32( buffer + 4 );

		if ( ( declared < 12 ) || ( declared > actual ) )
		{
			break;
		}

		return ( declared );
	}

	return ( 0 );
}

// --

BOOL
MBIM_Exchange( struct Session *session, U8 *buffer, U32 type, U16 size, U32 transaction )
{
	Put32( buffer, type );

	Put32( buffer + 4, size );

	Put32( buffer + 8, transaction );

	return ( Control( session, buffer, size, FALSE ) == size );
}

// --
