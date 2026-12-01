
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
#define NCM_EXTENDED_HEADER 0x1d
#define NCM_EXTENDED_FEATURE 0x1e
#define NCM_EXTENDED_SUPPORTED 0x80
#define NCM_GET_EXTENDED_MODE 0x8b
#define NCM_GET_EXTENDED_CAPABILITIES 0x8d
#define NCM_HEADER_SIZE 5U

// --

static const char *const FeatureNames[] =
{
	NULL, "Medium handling", "Function wake", "Presence offload", "Transmit offload", "Receive offload"
};

struct NCMFeatureCode
{
	const char *Name;
	U8 Length;
};

static const struct NCMFeatureCode FeatureCodes[][7] =
{
	[1] = { { "Virtual Wire", 14 }, { "Ethernet", 14 } },
	[2] = { { "media connect", 5 }, { "media disconnect", 5 }, { "magic packet", 5 },
		{ "pattern filter", 9 }, { "any packet", 7 }, { "TCP/UDP port", 7 }, { "mDNS responder", 5 } },
	[3] = { { "ARP", 7 }, { "neighbor solicitation", 7 }, { "mDNS", 9 } },
	[4] = { { "checksum", 7 }, { "segmentation", 9 }, { "VLAN insertion", 5 } },
	[5] = { { "checksum", 7 }, { "coalescing", 9 }, { "VLAN stripping", 5 },
		{ "RSS", 7 }, { "store bad packets", 5 } }
};

// --

static U16
Little16( const U8 *data )
{
	return ( data[0] | ( (U16) data[1] << 8 ) );
}

// --

static S32
SupportsExtended( const struct LegacyTarget *target )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	S32 selected;
	S32 found;
	S32 supported;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	selected = FALSE;
	found = FALSE;
	supported = FALSE;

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
				( desc[5] == USBCLASS_CDC_Control ) && ( desc[6] == 0x0d ) && ( ! desc[7] );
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
				supported = ( desc[5] & NCM_EXTENDED_SUPPORTED ) != 0;
			}
		}
	}

	free( config );

	return ( ( offset == size ) && ( supported ) );
}

// --

static S32
ValidHeader( const U8 *header )
{
	return ( ( header[0] == NCM_HEADER_SIZE ) && ( header[1] == NCM_CS_INTERFACE ) &&
		( header[2] == NCM_EXTENDED_HEADER ) && ( Little16( header + 3 ) >= NCM_HEADER_SIZE ) );
}

// --

static const struct NCMFeatureCode *
FeatureCode( U8 feature, U8 code )
{
	if ( ( feature >= sizeof( FeatureCodes ) / sizeof( *FeatureCodes ) ) ||
		( code >= sizeof( FeatureCodes[0] ) / sizeof( *FeatureCodes[0] ) ) ||
		( ! FeatureCodes[feature][code].Length ) )
	{
		return ( NULL );
	}

	return ( &FeatureCodes[feature][code] );
}

// --

static S32
ValidFeatures( const U8 *data, U32 size )
{
	const struct NCMFeatureCode *code;

	const U8 *desc;
	U32 offset;
	U32 length;

	for ( offset = NCM_HEADER_SIZE; offset < size; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) || ( ( desc[1] == NCM_CS_INTERFACE ) && ( length < 3 ) ) )
		{
			return ( FALSE );
		}

		if ( ( desc[1] == NCM_CS_INTERFACE ) && ( desc[2] == NCM_EXTENDED_HEADER ) )
		{
			return ( FALSE );
		}

		if ( ( desc[1] == NCM_CS_INTERFACE ) && ( desc[2] == NCM_EXTENDED_FEATURE ) )
		{
			if ( ( length < 4 ) || ( ( desc[3] == 1 ) && ( length != 14 ) ) ||
				( ( desc[3] >= 2 ) && ( desc[3] <= 5 ) && ( length < 5 ) ) )
			{
				return ( FALSE );
			}

			if ( length >= 5 )
			{
				code = FeatureCode( desc[3], desc[4] );

				if ( ( code ) && ( length != code->Length ) )
				{
					return ( FALSE );
				}
			}
		}
	}

	return ( TRUE );
}

// --

static void
ShowFeatures( const U8 *data, U32 size )
{
	const struct NCMFeatureCode *code;

	const U8 *desc;
	const char *label;
	U32 offset;
	U32 idx;
	U8 feature;

	for ( offset = NCM_HEADER_SIZE; offset < size; offset += desc[0] )
	{
		desc = data + offset;

		if ( ( desc[1] != NCM_CS_INTERFACE ) || ( desc[2] != NCM_EXTENDED_FEATURE ) )
		{
			continue;
		}

		feature = desc[3];
		label = feature < sizeof( FeatureNames ) / sizeof( *FeatureNames ) ? FeatureNames[feature] : NULL;

		if ( label )
		{
			code = FeatureCode( feature, desc[4] );

			printf( "%s, %s (0x%02X)", label, code ? code->Name : "unknown code", (unsigned) desc[4] );

			for ( idx = 5; idx < desc[0]; idx++ )
			{
				printf( " %02X", (unsigned) desc[idx] );
			}

			putchar( '\n' );
		}
		else
		{
			printf( "Unknown NCM feature 0x%02X (%u bytes)\n", (unsigned) feature, (unsigned) desc[0] );
		}
	}
}

// --

S32
Legacy_NCMCapabilities( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	U8 header[NCM_HEADER_SIZE];
	U8 mode[2];
	U8 alternate;
	U8 *data;
	U16 interface;
	U16 size;
	U16 operating_mode;
	S32 valid;

	if ( ( target->Interface.IFC_Num > 255 ) || ( ! SupportsExtended( target ) ) )
	{
		fputs( "No NCM extended capabilities advertised on this interface.\n", stderr );

		return ( FALSE );
	}

	interface = target->Interface.IFC_Num;

	if ( ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, 0, interface, &alternate, 1 ) != 1 ) || ( alternate ) )
	{
		fputs( "Could not confirm the native NCM control alternate.\n", stderr );

		return ( FALSE );
	}

	if ( ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		NCM_GET_EXTENDED_MODE, 0, interface, mode, sizeof( mode ) ) != sizeof( mode ) ) ||
		( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		NCM_GET_EXTENDED_CAPABILITIES, 0, interface, header, sizeof( header ) ) != sizeof( header ) ) ||
		( ! ValidHeader( header ) ) )
	{
		fputs( "Invalid or unavailable NCM capability response.\n", stderr );

		return ( FALSE );
	}

	size = Little16( header + 3 );

	data = malloc( size );

	if ( ! data )
	{
		return ( FALSE );
	}

	valid = ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		NCM_GET_EXTENDED_CAPABILITIES, 0, interface, data, size ) == size ) &&
		( ! memcmp( header, data, sizeof( header ) ) ) && ( ValidFeatures( data, size ) );

	if ( valid )
	{
		operating_mode = Little16( mode );

		printf( "NCM capability mode 0x%04X (%s)\n", (unsigned) operating_mode,
			operating_mode == 0 ? "NCM 1.0" : operating_mode == 1 ? "NCM 1.1" : "reserved" );

		ShowFeatures( data, size );
	}
	else
	{
		fputs( "Invalid or incomplete NCM feature descriptors.\n", stderr );
	}

	free( data );

	return ( valid );
}

// --
