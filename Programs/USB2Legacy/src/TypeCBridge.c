
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TypeCBridge.h"
#include "../../../inc_Private/USB2TypeCBridge.h"

// --

#define PPM_BC_SUPPORTED 0x02
#define PPM_PD_SUPPORTED 0x04
#define PPM_SOURCE_MODES 0x05
#define PPM_SINK_MODES 0x06
#define PPM_POWER_PROVIDER 0x01
#define PPM_POWER_CONSUMER 0x02
#define PPM_ADVERTISED_SOURCE_PDOS ( 1U << 19 )
#define PPM_MAXIMUM_SOURCE_PDOS ( 2U << 19 )

// --

static S32
ReadCapability( const struct LegacyTarget *target, U8 capability[7], U8 *address )
{
	const U8 *desc;

	U8 *config;
	U32 size;
	U32 total;
	U32 offset;
	U32 length;
	U32 speed;
	U32 first;
	U32 last;
	S32 found;

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) )
	{
		return ( FALSE );
	}

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = FALSE;
	total = config[2] | ( (U32) config[3] << 8 );
	first = 0;
	last = 0;

	if ( ( config[0] == 9 ) && ( config[1] == DSCTYPE_Configuration ) && ( total >= 9 ) && ( total <= size ) )
	{
		for ( offset = 9; offset + 2 <= total; offset += length )
		{
			desc = config + offset;
			length = desc[0];

			if ( ( length < 2 ) || ( length > total - offset ) )
			{
				break;
			}

			if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( length >= 8 ) )
			{
				first = desc[2];
				last = first + desc[3];
			}

			if ( ( USB2_BridgeInterface( desc, length ) ) && ( desc[2] == target->Interface.IFC_Num ) && ( ! desc[3] ) )
			{
				found = ( ( desc[2] < first ) || ( desc[2] >= last ) ) &&
					( ! USB2_BridgeValidate( desc, total - offset, speed, address ) );

				if ( found )
				{
					memcpy( capability, desc + 9, USB2_BRIDGE_CAPABILITY_SIZE );
				}

				break;
			}
		}
	}

	free( config );

	return ( found );
}

// --

S32
Legacy_BridgeMatch( struct LegacyTarget *target )
{
	U8 capability[USB2_BRIDGE_CAPABILITY_SIZE];

	return ( ReadCapability( target, capability, &target->InterruptIn ) );
}

// --

// Bit order from Bridge 1.1 Table 4-29.
static const char * const PPMErrorReasons[] =
{
	"unrecognized PPM command",
	"nonexistent connector number",
	"invalid PPM command parameters",
	"incompatible connector partner",
	"CC communication error",
	"dead battery condition",
	"contract negotiation failure",
	"overcurrent",
	"undefined or unknown error",
	"port partner rejected swap",
	"partner sent hard reset",
	"PPM policy conflict",
	"swap rejected"
};

// --

void
Legacy_BridgeShowError( U8 command, const U8 data[PPM_ERROR_STATUS_LENGTH] )
{
	U32 flags;
	U32 i;

	flags = data[0] | ( (U32) data[1] << 8 );

	if ( command )
	{
		fprintf( stderr, "PPM command 0x%02X failed (error information 0x%04X)\n", (unsigned) command, (unsigned) flags );
	}
	else
	{
		fprintf( stderr, "PPM asynchronous error information 0x%04X\n", (unsigned) flags );
	}

	for ( i = 0; i < sizeof( PPMErrorReasons ) / sizeof( PPMErrorReasons[0] ); i++ )
	{
		if ( flags & ( 1UL << i ) )
		{
			fprintf( stderr, "  %s\n", PPMErrorReasons[i] );
		}
	}

	fputs( "  Vendor error data", stderr );

	for ( i = 2; i < PPM_ERROR_STATUS_LENGTH; i++ )
	{
		fprintf( stderr, " %02X", (unsigned) data[i] );
	}

	fputc( '\n', stderr );
}

// --

static S32
ValidConnectorCount( const U8 *data, U32 connectors )
{
	U32 count;

	count = 0;

	while ( connectors )
	{
		count += connectors & 1;
		connectors >>= 1;
	}

	if ( count != ( data[4] & 127 ) )
	{
		fputs( "PPM connector count disagrees with the Bridge capability mask.\n", stderr );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
ShowPlatformCapability( const U8 *data )
{
	printf( "%u connectors, attributes %02X%02X%02X%02X\n",
		data[4] & 127, data[3], data[2], data[1], data[0] );

	printf( "  Disabled State support: %s\n", ( data[0] & 0x01 ) ? "yes" : "no" );

	printf( "  Battery Charging support: %s\n", ( data[0] & PPM_BC_SUPPORTED ) ? "yes" : "no" );

	printf( "  Power Delivery support: %s\n", ( data[0] & PPM_PD_SUPPORTED ) ? "yes" : "no" );

	if ( data[1] & 0x01 )
	{
		puts( "  Power source: AC supply" );
	}

	if ( data[1] & 0x04 )
	{
		puts( "  Power source: other" );
	}

	if ( data[1] & 0x40 )
	{
		puts( "  Power source: VBUS" );
	}

	if ( data[1] & 0x80 )
	{
		puts( "  Charge-through connector" );
	}

	// Revision bytes are little-endian BCD. Optional features and alternate modes are reserved in Bridge 1.1.
	if ( data[0] & PPM_BC_SUPPORTED )
	{
		printf( "  Battery Charging revision %X.%02X\n", data[11], data[10] );
	}

	if ( data[0] & PPM_PD_SUPPORTED )
	{
		printf( "  Power Delivery revision %X.%02X\n", data[13], data[12] );
	}

	printf( "  USB Type-C revision %X.%02X\n", data[15], data[14] );
}

// --

// Bit order and applicable operation modes from Bridge 1.1 Table 4-18.
static const struct
{
	const char *Name;
	U8 ValidModes;
} ConnectorFeatures[] =
{
	{ "Rp only", 0 },
	{ "Rd only", 0 },
	{ "Dual role (Rp/Rd)", 0 },
	{ "Analog Audio Accessory Mode", 0 },
	{ "Debug Accessory Mode", 0 },
	{ "USB 2.0", 0 },
	{ "USB 3.2", 0 },
	{ "Alternate Mode", 0 },
	{ "Power provider", 0x05 },
	{ "Power consumer", 0x06 },
	{ "Swap to DFP (host data role)", 0x07 },
	{ "Swap to UFP (device data role)", 0x07 },
	{ "Swap to source", 0x04 },
	{ "Swap to sink", 0x04 },
};

// --

static void
ShowConnectorCapability( U32 connector, const U8 *data )
{
	U32 flags;
	U32 index;
	U8 modes;

	modes = data[0];
	flags = modes | ( (U32) data[1] << 8 );

	printf( "Connector %u capabilities 0x%04X\n", (unsigned) connector, (unsigned) flags );

	for ( index = 0; index < sizeof( ConnectorFeatures ) / sizeof( *ConnectorFeatures ); index++ )
	{
		if ( ( flags & ( 1U << index ) ) &&
			( ( ! ConnectorFeatures[index].ValidModes ) || ( modes & ConnectorFeatures[index].ValidModes ) ) )
		{
			printf( "  %s\n", ConnectorFeatures[index].Name );
		}
	}
}

// --

void
Legacy_BridgeShowStatus( U32 connector, const U8 *data )
{
	static const char * const power_modes[] =
	{
		"no consumer", "USB default current", "Battery Charging", "Power Delivery",
		"Type-C 1.5 A", "Type-C 3 A", "reserved", "reserved"
	};
	static const char * const partners[] =
	{
		"reserved", "DFP", "UFP", "powered cable without UFP", "powered cable with UFP",
		"debug accessory", "audio accessory", "reserved"
	};

	U8 mode;
	U8 provider;
	U8 flags;
	U8 limit;

	if ( ! ( data[2] & PPM_STATUS_CONNECTED ) )
	{
		printf( "Connector %u disconnected\n", (unsigned) connector );

		return;
	}

	mode = data[2] & PPM_STATUS_MODE_MASK;
	provider = data[2] & PPM_STATUS_PROVIDER;
	flags = ( data[2] >> 5 ) | ( ( data[3] & 31 ) << 3 );

	printf( "Connector %u connected, power mode %u, %s\n",
		(unsigned) connector, (unsigned) mode, provider ? "provider" : "consumer" );

	printf( "  Power mode: %s\n", power_modes[mode] );

	printf( "  Partner: %s, flags 0x%02X%s%s\n", partners[data[3] >> 5], (unsigned) flags,
		( flags & 1 ) ? ", USB" : "", ( flags & 2 ) ? ", Alternate Mode" : "" );

	if ( mode == PPM_STATUS_PD )
	{
		printf( "  Request Data Object: 0x%02X%02X%02X%02X, source PDO position %u%s\n",
			data[7], data[6], data[5], data[4], (unsigned) ( data[7] >> 4 ),
			( data[7] & 4 ) ? ", capability mismatch" : "" );
	}

	if ( provider )
	{
		limit = ( data[8] >> 2 ) & 15;

		printf( "  Provider limitation flags: 0x%X%s%s\n", (unsigned) limit,
			( limit & 1 ) ? ", power budget lowered" : "",
			( limit & 2 ) ? ", reaching power budget limit" : "" );
	}
}

// --

static S32
ReadLocalPDO( struct BridgeWatch *watch, U32 connectors,
	U32 parameters, U8 expected, U8 *data, U8 *actual )
{
	U32 connector;
	U8 source;
	U8 modes;
	U8 role;

	connector = parameters & 0x7f;
	source = ( parameters & PPM_SOURCE_PDOS ) != 0;
	modes = source ? PPM_SOURCE_MODES : PPM_SINK_MODES;
	role = source ? PPM_POWER_PROVIDER : PPM_POWER_CONSUMER;

	if ( ! Legacy_BridgeCommand( watch, PPM_CAPABILITY, 0, 16, data, NULL ) )
	{
		return ( FALSE );
	}

	if ( ! ValidConnectorCount( data, connectors ) )
	{
		return ( FALSE );
	}

	if ( ! ( data[0] & PPM_PD_SUPPORTED ) )
	{
		fputs( "The Type-C Bridge does not advertise Power Delivery.\n", stderr );

		return ( FALSE );
	}

	if ( ! Legacy_BridgeCommand( watch, PPM_CONNECTOR_CAPABILITY, connector, 2, data, NULL ) )
	{
		return ( FALSE );
	}

	if ( ( ! ( data[0] & modes ) ) || ( ! ( data[1] & role ) ) )
	{
		fprintf( stderr, "Connector %u does not advertise %s power.\n", (unsigned) connector,
			source ? "source" : "sink" );

		return ( FALSE );
	}

	if ( parameters & PPM_ADVERTISED_SOURCE_PDOS )
	{
		if ( ! Legacy_BridgeCommand( watch, PPM_STATUS, connector, PPM_STATUS_SIZE, data, NULL ) )
		{
			return ( FALSE );
		}

		if ( ! ( data[2] & PPM_STATUS_CONNECTED ) )
		{
			fprintf( stderr, "Connector %u must have a port partner to query advertised Source PDOs.\n", (unsigned) connector );

			return ( FALSE );
		}
	}

	return ( Legacy_BridgeCommand( watch, PPM_GET_PDOS, parameters, expected, data, actual ) );
}

// --

static S32
ReadPartnerPDO( struct BridgeWatch *watch,
	U32 parameters, U8 expected, U8 *data, U8 *actual )
{
	U32 connector;
	U8 status;
	S32 source;
	S32 provider;

	connector = parameters & 0x7f;

	if ( ! Legacy_BridgeCommand( watch, PPM_STATUS, connector, PPM_STATUS_SIZE, data, NULL ) )
	{
		return ( FALSE );
	}

	status = data[2];
	source = ( parameters & PPM_SOURCE_PDOS ) != 0;
	provider = ( status & PPM_STATUS_PROVIDER ) != 0;

	if ( ( ! ( status & PPM_STATUS_CONNECTED ) ) || ( ( status & PPM_STATUS_MODE_MASK ) != PPM_STATUS_PD ) ||
		( provider == source ) )
	{
		fprintf( stderr, "Connector %u must be %s a connected PD partner.\n",
			(unsigned) connector, source ? "consuming power from" : "supplying power to" );

		return ( FALSE );
	}

	return ( Legacy_BridgeCommand( watch, PPM_GET_PDOS,
		parameters | PPM_PARTNER_PDOS, expected, data, actual ) );
}

// --

static void
ShowPDO( const U8 *data, S32 source )
{
	U32 pdo;
	U32 maximum_voltage;
	U32 minimum_voltage;
	U32 type;
	U32 limit;

	pdo = ( (U32) data[3] << 24 ) | ( (U32) data[2] << 16 ) | ( (U32) data[1] << 8 ) | data[0];
	type = pdo >> 30;
	minimum_voltage = ( ( pdo >> 10 ) & 0x3ff ) * 50;
	limit = pdo & 0x3ff;

	printf( "0x%08X", (unsigned) pdo );

	if ( ! type )
	{
		printf( ", Fixed Supply %u mV, %s current %u mA", (unsigned) minimum_voltage,
			source ? "maximum" : "operating", (unsigned) limit * 10 );
	}
	else if ( type == 1 )
	{
		maximum_voltage = ( ( pdo >> 20 ) & 0x3ff ) * 50;

		printf( ", Battery %u-%u mV, %s power %u mW", (unsigned) minimum_voltage, (unsigned) maximum_voltage,
			source ? "maximum" : "operating", (unsigned) limit * 250 );
	}
	else if ( type == 2 )
	{
		maximum_voltage = ( ( pdo >> 20 ) & 0x3ff ) * 50;

		printf( ", Variable Supply %u-%u mV, %s current %u mA", (unsigned) minimum_voltage, (unsigned) maximum_voltage,
			source ? "maximum" : "operating", (unsigned) limit * 10 );
	}
	else if ( ( source ) && ( ! ( pdo & 0x30000000U ) ) )
	{
		maximum_voltage = ( ( pdo >> 17 ) & 0xff ) * 100;
		minimum_voltage = ( ( pdo >> 8 ) & 0xff ) * 100;
		limit = ( pdo & 0x7f ) * 50;

		printf( ", SPR PPS %u-%u mV, maximum current %u mA%s", (unsigned) minimum_voltage,
			(unsigned) maximum_voltage, (unsigned) limit, ( pdo & 0x08000000U ) ? ", power limited" : "" );
	}
	else if ( ( source ) && ( ( pdo & 0x30000000U ) == 0x20000000U ) )
	{
		printf( ", SPR AVS 9-15 V maximum current %u mA, 15-20 V ",
			(unsigned) ( ( pdo >> 10 ) & 0x3ff ) * 10 );

		if ( limit )
		{
			printf( "maximum current %u mA", (unsigned) limit * 10 );
		}
		else
		{
			fputs( "unavailable", stdout );
		}

		printf( ", peak current code %u", (unsigned) ( ( pdo >> 26 ) & 3 ) );
	}

	putchar( '\n' );
}

// --

void
Legacy_BridgeShowPDOPage( U32 connector, U32 offset, const char *kind, const U8 *data, U8 length, S32 source )
{
	U32 idx;

	if ( ! length )
	{
		printf( "Connector %u has no %s PDOs at offset %u.\n",
			(unsigned) connector, kind, (unsigned) offset );

		return;
	}

	for ( idx = 0; idx < length; idx += PPM_PDO_SIZE )
	{
		printf( "Connector %u %s PDO %u ",
			(unsigned) connector, kind, (unsigned) ( offset + idx / PPM_PDO_SIZE ) );

		ShowPDO( data + idx, source );
	}
}

// --

S32
Legacy_BridgeRunQuery( struct BridgeWatch *watch, U32 connectors, int argc, char **argv )
{
	U8 data[PPM_MAX_DATA];
	U32 connector;
	U32 pdo_offset;
	U32 pdo_count;
	U32 source_caps;
	U32 parameters;
	U8 command;
	U8 expected;
	U8 actual;
	S32 source;
	S32 partner;
	S32 result;

	connector = 0;
	expected = 0;
	source = FALSE;
	partner = FALSE;
	pdo_offset = 0;
	pdo_count = 1;
	source_caps = 0;

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "capabilities" ) ) )
	{
		command = PPM_CAPABILITY;
		expected = 16;
	}
	else if ( ( ( argc == 2 ) || ( argc == 4 ) ) &&
		( Legacy_Number( argv[1], 15, &connector ) ) &&
		( connector ) && ( connectors & ( 1U << connector ) ) )
	{
		if ( ( argc == 2 ) && ( ! strcmp( argv[0], "connector-capabilities" ) ) )
		{
			command = PPM_CONNECTOR_CAPABILITY;
			expected = 2;
		}
		else if ( ( argc == 2 ) && ( ! strcmp( argv[0], "status" ) ) )
		{
			command = PPM_STATUS;
			expected = PPM_STATUS_SIZE;
		}
		else if ( ( ! strcmp( argv[0], "source-pdo" ) ) || ( ! strcmp( argv[0], "sink-pdo" ) ) ||
			( ! strcmp( argv[0], "source-pdo-advertised" ) ) || ( ! strcmp( argv[0], "source-pdo-maximum" ) ) ||
			( ! strcmp( argv[0], "partner-source-pdo" ) ) || ( ! strcmp( argv[0], "partner-sink-pdo" ) ) )
		{
			command = PPM_GET_PDOS;

			partner = ! strncmp( argv[0], "partner-", 8 );

			if ( ! strcmp( argv[0], "source-pdo-advertised" ) )
			{
				source_caps = PPM_ADVERTISED_SOURCE_PDOS;
			}
			else if ( ! strcmp( argv[0], "source-pdo-maximum" ) )
			{
				source_caps = PPM_MAXIMUM_SOURCE_PDOS;
			}

			source = ( source_caps ) || ( ! strcmp( argv[0], "source-pdo" ) ) || ( ! strcmp( argv[0], "partner-source-pdo" ) );

			if ( ( argc == 4 ) && ( ( ! Legacy_Number( argv[2], 255, &pdo_offset ) ) ||
				( ! Legacy_Number( argv[3], PPM_MAX_DATA / PPM_PDO_SIZE, &pdo_count ) ) ||
				( ! pdo_count ) || ( pdo_count > 256 - pdo_offset ) ) )
			{
				return ( FALSE );
			}
		}
		else
		{
			return ( FALSE );
		}
	}
	else
	{
		return ( FALSE );
	}

	if ( ! watch )
	{
		return ( TRUE );
	}

	if ( command == PPM_GET_PDOS )
	{
		parameters = connector | ( pdo_offset << PPM_PDO_OFFSET_SHIFT ) |
			( ( pdo_count - 1 ) << PPM_PDO_COUNT_SHIFT ) | ( source ? PPM_SOURCE_PDOS : 0 ) | source_caps;
		expected = pdo_count * PPM_PDO_SIZE;

		result = partner ? ReadPartnerPDO( watch, parameters, expected, data, &actual ) :
			ReadLocalPDO( watch, connectors, parameters, expected, data, &actual );
	}
	else
	{
		result = Legacy_BridgeCommand( watch, command, connector, expected, data, NULL );
	}

	if ( ( result ) && ( command == PPM_CAPABILITY ) )
	{
		result = ValidConnectorCount( data, connectors );
	}

	if ( result )
	{
		if ( command == PPM_CAPABILITY )
		{
			ShowPlatformCapability( data );
		}
		else if ( command == PPM_CONNECTOR_CAPABILITY )
		{
			ShowConnectorCapability( connector, data );
		}
		else if ( command == PPM_GET_PDOS )
		{
			const char *kind;

			kind = source ? "partner Source" : "partner Sink";

			if ( source_caps == PPM_ADVERTISED_SOURCE_PDOS )
			{
				kind = "advertised local Source";
			}
			else if ( source_caps == PPM_MAXIMUM_SOURCE_PDOS )
			{
				kind = "maximum local Source";
			}
			else if ( ! partner )
			{
				kind = source ? "current local Source" : "local Sink";
			}

			if ( argc == 4 )
			{
				Legacy_BridgeShowPDOPage( connector, pdo_offset, kind, data, actual, source );
			}
			else if ( actual )
			{
				printf( "Connector %u first %s PDO ", (unsigned) connector, kind );

				ShowPDO( data, source );
			}
			else
			{
				printf( "Connector %u has no %s PDO.\n", (unsigned) connector, kind );
			}
		}
		else
		{
			Legacy_BridgeShowStatus( connector, data );
		}
	}

	return ( result );
}

// --


S32
Legacy_Bridge( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U8 capability[USB2_BRIDGE_CAPABILITY_SIZE];
	U8 address;
	U32 connectors;
	U32 alternate;

	if ( ! ReadCapability( target, capability, &address ) )
	{
		return ( FALSE );
	}

	connectors = ( capability[4] & ~1U ) | ( (U32) capability[5] << 8 );

	if ( ! argc )
	{
		printf( "Type-C Bridge %X.%02X, connector mask %04X, attributes %02X\n",
			capability[3], capability[2], (unsigned) connectors, capability[6] );

		return ( TRUE );
	}

	if ( ( ! reg ) || ( address != target->InterruptIn ) ||
		( USB2_Attr_Get( target->Interface.IFC_ID, USB2Tag_Attr_ActiveAlternate, &alternate,
			sizeof( alternate ) ) != sizeof( alternate ) ) || ( alternate ) )
	{
		fputs( "Could not verify the active Type-C Bridge notification endpoint.\n", stderr );

		return ( FALSE );
	}

	if ( ! strcmp( argv[0], "billboard" ) )
	{
		if ( ! ( capability[6] & BRIDGE_ATTR_BILLBOARD ) )
		{
			fputs( "This bridge does not advertise Billboard notifications.\n", stderr );

			return ( FALSE );
		}

		return ( Legacy_BridgeBillboard( reg, target, ( capability[6] & BRIDGE_ATTR_PPM ) ? connectors : 0, argc - 1, argv + 1 ) );
	}

	if ( ( ! ( capability[6] & BRIDGE_ATTR_PPM ) ) || ( ! connectors ) )
	{
		fputs( "This bridge does not expose a PPM with usable connectors.\n", stderr );

		return ( FALSE );
	}

	return ( Legacy_BridgePPM( reg, target, connectors, argc, argv ) );
}

// --
