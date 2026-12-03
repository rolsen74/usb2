
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define NCM_CS_INTERFACE 0x24
#define NCM_FUNCTIONAL 0x1a
#define NCM_HAS_ADDRESS 0x02
#define NCM_HAS_DATAGRAM_SIZE 0x08
#define NCM_HAS_CRC_MODE 0x10
#define NCM_HAS_INPUT_DATAGRAMS 0x20
#define NCM_EXTENDED_SUPPORTED 0x80
#define NCM_GET_NTB_PARAMETERS 0x80
#define NCM_GET_NET_ADDRESS 0x81
#define NCM_GET_NTB_FORMAT 0x83
#define NCM_GET_NTB_INPUT_SIZE 0x85
#define NCM_GET_MAX_DATAGRAM_SIZE 0x87
#define NCM_GET_CRC_MODE 0x89
#define NCM_GET_EXTENDED_MODE 0x8b
#define NCM_PARAMS_SIZE 28

// --

struct NCMQuery
{
	const char *Name;
	U8 Request;
	U8 Length;
	U8 Capability;
};

// --

static const struct NCMQuery Queries[] =
{
	{ "parameters",    NCM_GET_NTB_PARAMETERS,    NCM_PARAMS_SIZE, 0 },
	{ "net-address",   NCM_GET_NET_ADDRESS,       6, NCM_HAS_ADDRESS },
	{ "ntb-format",    NCM_GET_NTB_FORMAT,        2, 0 },
	{ "input-size",    NCM_GET_NTB_INPUT_SIZE,    4, 0 },
	{ "max-datagram",  NCM_GET_MAX_DATAGRAM_SIZE, 2, NCM_HAS_DATAGRAM_SIZE },
	{ "crc-mode",      NCM_GET_CRC_MODE,          2, NCM_HAS_CRC_MODE },
};

// --

static U16
Little16( const U8 *data )
{
	return ( data[0] | ( (U16) data[1] << 8 ) );
}

// --

static U32
Little32( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

S32
Legacy_NCMControl( struct USB2_Register *reg, const struct LegacyTarget *target, U8 *capabilities )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	S32 selected;
	S32 found;
	U8 advertised;
	U8 alternate;

	if ( target->Interface.IFC_Num > 255 )
	{
		return ( FALSE );
	}

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	selected = FALSE;
	found = FALSE;
	advertised = 0;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				break;
			}

			selected = ( desc[2] == target->Interface.IFC_Num ) && ( ! desc[3] ) &&
				( desc[5] == USBCLASS_CDC_Control ) && ( desc[6] == 0x0d ) && ( ! desc[7] || desc[7] == 0xfe );
		}
		else if ( ( selected ) && ( desc[1] == NCM_CS_INTERFACE ) )
		{
			if ( length < 3 )
			{
				break;
			}

			if ( desc[2] == NCM_FUNCTIONAL )
			{
				if ( ( found ) || ( length != 6 ) || ( Little16( desc + 3 ) != 0x0100 ) )
				{
					break;
				}

				found = TRUE;
				advertised = desc[5];
			}
		}
	}

	free( config );

	if ( ( offset != size ) || ( ! found ) )
	{
		fputs( "No valid native NCM functional descriptor on this interface.\n", stderr );

		return ( FALSE );
	}

	if ( ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, 0, target->Interface.IFC_Num, &alternate, 1 ) != 1 ) || ( alternate ) )
	{
		fputs( "Could not confirm the native NCM control alternate.\n", stderr );

		return ( FALSE );
	}

	*capabilities = advertised;

	return ( TRUE );
}

// --

static const struct NCMQuery *
FindQuery( const char *command )
{
	U32 index;

	for ( index = 0 ; index < sizeof( Queries ) / sizeof( Queries[0] ) ; index++ )
	{
		if ( ! strcmp( command, Queries[index].Name ) )
		{
			return ( &Queries[index] );
		}
	}

	return ( NULL );
}

// --

S32
Legacy_NCMParameterCommand( const char *command )
{
	return ( FindQuery( command ) != NULL );
}

// --

static S32
ReadParameter( struct USB2_Register *reg, U16 interface, U8 request, U8 *data, U16 size )
{
	return ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		request, 0, interface, data, size ) == size );
}

// --

static S32
ReadParameters( struct USB2_Register *reg, U16 interface, S32 extended, U8 *data )
{
	return ( ( ReadParameter( reg, interface, NCM_GET_NTB_PARAMETERS, data, NCM_PARAMS_SIZE ) ) &&
		( Little16( data ) == NCM_PARAMS_SIZE ) && ( ( extended ) || ( Little16( data + 2 ) & 1 ) ) );
}

// --

static S32
ReadMode( struct USB2_Register *reg, U16 interface, U8 capabilities, U16 *mode )
{
	U8 data[2];

	*mode = 0;

	if ( capabilities & NCM_EXTENDED_SUPPORTED )
	{
		if ( ! ReadParameter( reg, interface, NCM_GET_EXTENDED_MODE, data, sizeof( data ) ) )
		{
			return ( FALSE );
		}

		*mode = Little16( data );
	}

	return ( *mode <= 1 );
}

// --

static S32
ShowFormat( struct USB2_Register *reg, U16 interface, U16 mode )
{
	U8 data[NCM_PARAMS_SIZE];

	if ( mode == 1 )
	{
		puts( "NTB format NCM 1.1 extended" );

		return ( TRUE );
	}

	if ( ! ReadParameters( reg, interface, FALSE, data ) )
	{
		return ( FALSE );
	}

	mode = 0;

	if ( Little16( data + 2 ) & 2 )
	{
		if ( ! ReadParameter( reg, interface, NCM_GET_NTB_FORMAT, data, 2 ) )
		{
			return ( FALSE );
		}

		mode = Little16( data );

		if ( mode > 1 )
		{
			return ( FALSE );
		}
	}

	printf( "NTB format NTB%s\n", mode ? "32" : "16" );

	return ( TRUE );
}

// --

static S32
ShowParameter( struct USB2_Register *reg, U16 interface, U8 capabilities, U16 mode, const struct NCMQuery *query )
{
	static const U8 zero_address[6] = { 0 };

	U8 data[NCM_PARAMS_SIZE];
	U16 size;
	U16 value;

	size = query->Length;

	if ( query->Request == NCM_GET_NTB_FORMAT )
	{
		return ( ShowFormat( reg, interface, mode ) );
	}

	if ( query->Request == NCM_GET_NTB_PARAMETERS )
	{
		if ( ! ReadParameters( reg, interface, mode, data ) )
		{
			return ( FALSE );
		}

		if ( mode )
		{
			puts( "NTB format NCM 1.1 extended" );
		}
		else
		{
			printf( "NTB formats NTB16%s\n", ( Little16( data + 2 ) & 2 ) ? ", NTB32" : "" );
		}

		printf( "Bulk IN limit %lu, divisor %u, payload remainder %u, NDP alignment %u\n",
			(unsigned long) Little32( data + 4 ), (unsigned) Little16( data + 8 ), (unsigned) Little16( data + 10 ),
			(unsigned) Little16( data + 12 ) );

		printf( "Bulk OUT limit %lu, divisor %u, payload remainder %u, NDP alignment %u, datagram limit %u (0 = unlimited)\n",
			(unsigned long) Little32( data + 16 ), (unsigned) Little16( data + 20 ), (unsigned) Little16( data + 22 ),
			(unsigned) Little16( data + 24 ), (unsigned) Little16( data + 26 ) );

		return ( TRUE );
	}

	if ( ( query->Request == NCM_GET_NTB_INPUT_SIZE ) && ( capabilities & NCM_HAS_INPUT_DATAGRAMS ) )
	{
		size = 8;
	}

	if ( ! ReadParameter( reg, interface, query->Request, data, size ) )
	{
		return ( FALSE );
	}

	value = Little16( data );

	switch ( query->Request )
	{
		case NCM_GET_NET_ADDRESS:
		{
			if ( ( data[0] & 1 ) || ( ! memcmp( data, zero_address, sizeof( zero_address ) ) ) )
			{
				return ( FALSE );
			}

			printf( "Current network address %02X:%02X:%02X:%02X:%02X:%02X\n",
				(unsigned) data[0], (unsigned) data[1], (unsigned) data[2],
				(unsigned) data[3], (unsigned) data[4], (unsigned) data[5] );
			break;
		}

		case NCM_GET_NTB_INPUT_SIZE:
		{
			if ( Little32( data ) < 2048 )
			{
				return ( FALSE );
			}

			printf( "Bulk IN NTB size %lu bytes\n", (unsigned long) Little32( data ) );

			if ( size == 8 )
			{
				printf( "Bulk IN datagram limit %u (0 = unlimited)\n", (unsigned) Little16( data + 4 ) );
			}

			break;
		}

		case NCM_GET_MAX_DATAGRAM_SIZE:
		{
			if ( value < 1514 )
			{
				return ( FALSE );
			}

			printf( "Maximum datagram size %u bytes\n", (unsigned) value );
			break;
		}

		case NCM_GET_CRC_MODE:
		{
			if ( value > 1 )
			{
				return ( FALSE );
			}

			printf( "NCM receive CRC mode %s\n", value ? "on" : "off" );
			break;
		}
	}

	return ( TRUE );
}

// --

S32
Legacy_NCMParameters( struct USB2_Register *reg, const struct LegacyTarget *target, const char *command )
{
	const struct NCMQuery *query;

	U16 interface;
	U16 mode;
	U8 capabilities;

	query = FindQuery( command );

	if ( ( ! query ) || ( ! Legacy_NCMControl( reg, target, &capabilities ) ) )
	{
		return ( FALSE );
	}

	if ( ( query->Capability ) && ( ! ( capabilities & query->Capability ) ) )
	{
		fprintf( stderr, "NCM %s is not advertised on this interface.\n", command );

		return ( FALSE );
	}

	interface = target->Interface.IFC_Num;
	mode = 0;

	if ( ( ( query->Request == NCM_GET_NTB_FORMAT ) || ( query->Request == NCM_GET_NTB_PARAMETERS ) ||
		( query->Request == NCM_GET_CRC_MODE ) ) && ( ! ReadMode( reg, interface, capabilities, &mode ) ) )
	{
		fputs( "Could not determine the current NCM mode.\n", stderr );

		return ( FALSE );
	}

	if ( ( query->Request == NCM_GET_CRC_MODE ) && ( mode ) )
	{
		fputs( "CRC mode is available in NCM 1.0 mode only.\n", stderr );

		return ( FALSE );
	}

	if ( ! ShowParameter( reg, interface, capabilities, mode, query ) )
	{
		fprintf( stderr, "Invalid or unavailable NCM %s response.\n", command );

		return ( FALSE );
	}

	return ( TRUE );
}

// --
