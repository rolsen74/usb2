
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
	[3] = { { "ARP", 8 }, { "neighbor solicitation", 8 }, { "mDNS", 9 } },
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

				// Earlier NCM 1.1 revisions omitted the ARP and NS MAC-address limit.
				if ( ( code ) && ( length != code->Length ) &&
					( ( desc[3] != 3 ) || ( desc[4] > 1 ) || ( length != 7 ) ) )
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
ShowMedium( const U8 *medium )
{
	static const char * const speeds[] =
	{
		"10 Mbps half duplex", "10 Mbps full duplex",
		"100 Mbps half duplex", "100 Mbps full duplex",
		"1 Gbps", "2.5 Gbps", "5 Gbps", "10 Gbps", "25 Gbps", "40 Gbps",
		"50 Gbps", "100 Gbps", "200 Gbps", "400 Gbps"
	};

	U32 speed;
	U32 params;
	U32 bit;

	speed = Little16( medium + 2 ) | ( (U32) Little16( medium + 4 ) << 16 );

	params = Little16( medium + 6 ) | ( (U32) Little16( medium + 8 ) << 16 );

	printf( "  Unified notifications %s\n", medium[1] & 1 ? "supported" : "unavailable" );

	if ( speed == 0xffffffffU )
	{
		puts( "  Auto-negotiation supported" );
	}
	else if ( speed )
	{
		printf( "  %s %lu kbps\n", medium[0] == 1 ? "Highest supported speed" : "Medium speed", (unsigned long) speed );
	}
	else
	{
		puts( "  No medium" );
	}

	if ( medium[0] == 1 )
	{
		for ( bit = 0; bit < sizeof( speeds ) / sizeof( *speeds ); bit++ )
		{
			if ( params & ( 1U << bit ) )
			{
				printf( "  %s %s\n", speed == 0xffffffffU ? "Selectively advertised speed" : "Forced speed", speeds[bit] );
			}
		}

		printf( "  Energy Efficient Ethernet %s, transmit pause %s, receive pause %s\n",
			params & ( 1U << 31 ) ? "yes" : "no", params & ( 1U << 30 ) ? "yes" : "no",
			params & ( 1U << 29 ) ? "yes" : "no" );
	}
	else
	{
		printf( "  Can provide WAN to host %s, expects WAN from host %s\n",
			params & 2 ? "yes" : "no", params & 1 ? "yes" : "no" );
	}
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

			if ( ( feature == 1 ) && ( code ) )
			{
				ShowMedium( desc + 4 );
			}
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
	U8 capabilities;
	U8 *data;
	U16 interface;
	U16 size;
	U16 operating_mode;
	S32 valid;

	if ( ! Legacy_NCMControl( reg, target, &capabilities ) )
	{
		return ( FALSE );
	}

	if ( ! ( capabilities & NCM_EXTENDED_SUPPORTED ) )
	{
		fputs( "No NCM extended capabilities advertised on this interface.\n", stderr );

		return ( FALSE );
	}

	interface = target->Interface.IFC_Num;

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
