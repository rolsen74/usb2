
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "ContentSecurity.h"

// --

#define CSI_GET_SETTINGS 0x01
#define CSI_SET_SETTINGS 0x02
#define CSI_CHANGE_SETTINGS 0x01
#define CSI_CLASS_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define CSI_CLASS_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )

// --

static S32
Notify( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 data[255];
	U32 limit;
	U32 received;
	U32 requested;
	U32 length;
	U32 index;
	S32 error;
	S32 valid;

	resource = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_In, TAG_END );

	if ( ! resource )
	{
		return ( FALSE );
	}

	io = resource->IORequests[0];
	limit = resource->EndPointMax;
	length = limit < sizeof( data ) ? limit : sizeof( data );
	received = 0;
	valid = FALSE;

	while ( received < length )
	{
		requested = length - received;
		requested = requested < limit ? requested : limit;
		io->io_Command = CMD_READ;
		io->io_Data = data + received;
		io->io_Length = requested;
		io->io_TimeOut = LEGACY_TIMEOUT;
		io->io_AllowShortPackets = TRUE;

		error = DoIO( (PTR) io );

		if ( error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( resource );
		}

		if ( ( error ) || ( ! io->io_Actual ) || ( io->io_Actual > requested ) )
		{
			break;
		}

		received += io->io_Actual;
		length = data[0];

		if ( ( length < 3 ) || ( received > length ) || ( ( received < length ) && ( io->io_Actual < requested ) ) )
		{
			break;
		}

		if ( received == length )
		{
			valid = ( csi->Channels[data[1]] ) &&
				( ( data[2] >= 0x80 ) || ( ( data[2] == CSI_CHANGE_SETTINGS ) &&
					( length == 4 ) && ( CSI_SupportsMethod( csi, data[1], data[3] ) ) ) );

			break;
		}
	}

	USB2_EPRes_Release( resource );

	if ( valid )
	{
		printf( "Channel %u, notification %02X", data[1], data[2] );

		for ( index = 3; index < length; index++ )
		{
			printf( " %02X", data[index] );
		}

		putchar( '\n' );
	}

	return ( valid );
}

// --

static S32
ChannelSettings( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi, int argc, char **argv )
{
	U8 reply[2];
	U32 channel;
	U32 method;
	U16 index;

	if ( ( argc < 2 ) || ( ! Legacy_Number( argv[1], 255, &channel ) ) || ( ! csi->Channels[channel] ) )
	{
		return ( FALSE );
	}

	index = ( channel << 8 ) | number;

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "get" ) ) )
	{
		if ( ( Legacy_Control( reg, CSI_CLASS_IN, CSI_GET_SETTINGS, 0, index, reply, sizeof( reply ) ) != sizeof( reply ) ) ||
			( reply[1] ) )
		{
			return ( FALSE );
		}

		printf( "Channel %u, method %u\n", (unsigned) channel, reply[0] );

		return ( TRUE );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[0], "set" ) ) && ( Legacy_Number( argv[2], 255, &method ) ) &&
		( CSI_SupportsMethod( csi, channel, method ) ) )
	{
		return ( Legacy_Control( reg, CSI_CLASS_OUT, CSI_SET_SETTINGS, method, index, NULL, 0 ) == 0 );
	}

	return ( FALSE );
}

// --

S32
Legacy_ContentSecurity( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct CSIConfig csi;

	U8 *data;
	U32 size;
	U32 number;
	S32 result;

	data = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! data )
	{
		return ( FALSE );
	}

	memset( &csi, 0, sizeof( csi ) );

	number = target->Interface.IFC_Num;
	result = CSI_Parse( &csi, number, data, size );

	if ( result )
	{
		if ( ! argc )
		{
			CSI_Show( &csi );
		}
		else if ( ( argc == 1 ) && ( ! strcmp( argv[0], "notify" ) ) )
		{
			result = Notify( reg, number, &csi );
		}
		else
		{
			result = ChannelSettings( reg, number, &csi, argc, argv );
		}
	}

	free( data );

	return ( result );
}

// --
