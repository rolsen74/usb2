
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
#define CSI_CLASS_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define CSI_CLASS_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )

// --

S32
CSI_GetMethod( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi, U8 channel, U8 *method )
{
	U8 reply[2];
	U16 index;

	index = ( (U16) channel << 8 ) | number;

	if ( ( ! csi->Channels[channel] ) ||
		( Legacy_Control( reg, CSI_CLASS_IN, CSI_GET_SETTINGS, 0, index, reply, sizeof( reply ) ) != sizeof( reply ) ) ||
		( reply[1] ) )
	{
		return ( FALSE );
	}

	if ( ! CSI_SupportsMethod( csi, channel, reply[0] ) )
	{
		fprintf( stderr, "Channel %u returned unadvertised method %u.\n", channel, reply[0] );

		return ( FALSE );
	}

	*method = reply[0];

	return ( TRUE );
}

// --

S32
CSI_SetMethod( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi, U8 channel, U8 method )
{
	U16 index;

	index = ( (U16) channel << 8 ) | number;

	return ( ( CSI_SupportsMethod( csi, channel, method ) ) &&
		( Legacy_Control( reg, CSI_CLASS_OUT, CSI_SET_SETTINGS, method, index, NULL, 0 ) == 0 ) );
}

// --

static S32
ChannelSettings( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi, int argc, char **argv )
{
	U32 channel;
	U32 method;
	U8 active;

	if ( ( argc < 2 ) || ( ! Legacy_Number( argv[1], 255, &channel ) ) )
	{
		return ( FALSE );
	}

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "get" ) ) &&
		( CSI_GetMethod( reg, number, csi, channel, &active ) ) )
	{
		printf( "Channel %u, method %u\n", (unsigned) channel, active );

		return ( TRUE );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[0], "set" ) ) && ( Legacy_Number( argv[2], 255, &method ) ) )
	{
		return ( CSI_SetMethod( reg, number, csi, channel, method ) );
	}

	return ( FALSE );
}

// --

static S32
CSI_ActiveAlternate( struct USB2_Register *reg, U32 number, const U8 *data, U32 size, U8 *alternate )
{
	const U8 *desc;
	U32 offset;

	for ( offset = 0; offset + 2 <= size; offset += desc[0] )
	{
		desc = data + offset;

		if ( ( desc[0] < 2 ) || ( desc[0] > size - offset ) )
		{
			return ( FALSE );
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( desc[0] >= 9 ) && ( desc[2] == number ) && ( desc[3] ) )
		{
			return ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Interface, REQCODE_Get_Interface, 0,
				number, alternate, 1 ) == 1 );
		}
	}

	*alternate = 0;

	return ( TRUE );
}

// --

static S32
CSI_CachedAlternate( struct CSIConfig *csi, U32 number, const U8 *data, U32 size, U8 *alternate )
{
	const U8 *desc;
	U32 offset;

	for ( offset = 0; offset + 2 <= size; offset += desc[0] )
	{
		desc = data + offset;

		if ( ( desc[0] < 2 ) || ( desc[0] > size - offset ) )
		{
			break;
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( desc[0] >= 9 ) && ( desc[2] == number ) &&
			( desc[5] == USBCLASS_Content_Security ) && ( ! desc[6] ) && ( ! desc[7] ) )
		{
			memset( csi, 0, sizeof( *csi ) );

			if ( CSI_Parse( csi, number, desc[3], data, size ) )
			{
				*alternate = desc[3];

				return ( TRUE );
			}
		}
	}

	return ( FALSE );
}

// --

static U8 *
CSI_Load( struct USB2_Register *reg, const struct LegacyTarget *target, struct CSIConfig *csi, U8 *alternate )
{
	U8 *data;
	U32 size;
	U32 number;
	S32 valid;

	data = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! data )
	{
		return ( NULL );
	}

	number = target->Interface.IFC_Num;

	if ( reg )
	{
		memset( csi, 0, sizeof( *csi ) );

		valid = ( CSI_ActiveAlternate( reg, number, data, size, alternate ) ) &&
			( CSI_Parse( csi, number, *alternate, data, size ) );
	}
	else
	{
		valid = CSI_CachedAlternate( csi, number, data, size, alternate );
	}

	if ( ! valid )
	{
		free( data );

		return ( NULL );
	}

	return ( data );
}

// --

S32
Legacy_ContentSecurityValid( const struct LegacyTarget *target )
{
	struct CSIConfig csi;

	U8 *data;
	U8 alternate;

	data = CSI_Load( NULL, target, &csi, &alternate );

	if ( ! data )
	{
		return ( FALSE );
	}

	free( data );

	return ( TRUE );
}

// --

S32
Legacy_ContentSecurity( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct CSIConfig csi;

	U8 *data;
	U8 alternate;
	U32 number;
	U32 count;
	S32 result;

	data = CSI_Load( reg, target, &csi, &alternate );

	if ( ! data )
	{
		fputs( "No valid Content Security descriptors for the selected alternate.\n", stderr );

		return ( FALSE );
	}

	number = target->Interface.IFC_Num;
	count = 0;
	result = FALSE;

	if ( ! argc )
	{
		printf( "Interface %u, alternate %u\n", (unsigned) number, alternate );

		CSI_Show( &csi );

		result = TRUE;
	}
	else if ( ( argc == 1 ) && ( ! strcmp( argv[0], "notify" ) ) )
	{
		result = CSI_Notify( reg, number, &csi, FALSE, 1 );
	}
	else if ( ! strcmp( argv[0], "watch" ) )
	{
		if ( ( argc == 1 ) || ( ( argc == 2 ) && ( Legacy_Number( argv[1], LEGACY_LIMIT, &count ) ) && ( count ) ) )
		{
			result = CSI_Notify( reg, number, &csi, TRUE, count );
		}
	}
	else if ( ! strcmp( argv[0], "dtcp" ) )
	{
		result = CSI_DTCP( reg, number, &csi, argc - 1, argv + 1 );
	}
	else
	{
		result = ChannelSettings( reg, number, &csi, argc, argv );
	}

	free( data );

	return ( result );
}

// --
