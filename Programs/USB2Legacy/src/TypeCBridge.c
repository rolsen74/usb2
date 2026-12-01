
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define BRIDGE_CLASS 0x12
#define BRIDGE_PPM 0x01
#define BRIDGE_NOTIFY_PPM 0x01
#define BRIDGE_SEND_PPM 0x01
#define PPM_ACK 0x04
#define PPM_ENABLE 0x05
#define PPM_CAPABILITY 0x06
#define PPM_CONNECTOR_CAPABILITY 0x07
#define PPM_GET_PDOS 0x10
#define PPM_STATUS 0x12
#define PPM_GET_ERROR_STATUS 0x13
#define PPM_BUSY 0x10
#define PPM_ACKNOWLEDGED 0x20
#define PPM_ERROR 0x40
#define PPM_COMPLETED 0x80
#define PPM_ERROR_STATUS_LENGTH 16
#define PPM_BC_SUPPORTED 0x02
#define PPM_PD_SUPPORTED 0x04
#define PPM_SOURCE_MODES 0x05
#define PPM_SINK_MODES 0x06
#define PPM_POWER_PROVIDER 0x01
#define PPM_POWER_CONSUMER 0x02
#define PPM_STATUS_SIZE 9U
#define PPM_STATUS_MODE_MASK 0x07U
#define PPM_STATUS_PD 0x03U
#define PPM_STATUS_CONNECTED 0x08U
#define PPM_STATUS_PROVIDER 0x10U
#define PPM_MAX_DATA 56U
#define PPM_PDO_SIZE 4U
#define PPM_PARTNER_PDOS ( 1U << 7 )
#define PPM_PDO_OFFSET_SHIFT 8
#define PPM_SOURCE_PDOS ( 1U << 18 )
#define PPM_ADVERTISED_SOURCE_PDOS ( 1U << 19 )
#define PPM_MAXIMUM_SOURCE_PDOS ( 2U << 19 )
#define PPM_PDO_COUNT_SHIFT 21

enum PPMQueryResult
{
	PPM_QUERY_FAILED,
	PPM_QUERY_OK,
	PPM_QUERY_ERROR,
	PPM_QUERY_UNACKNOWLEDGED
};

// --

static S32
ReadCapability( const struct LegacyTarget *target, U8 capability[7] )
{
	U8 *config;
	const U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	S32 selected;
	S32 found;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	selected = FALSE;
	found = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( selected )
		{
			found = ( length == 7 ) && ( desc[1] == 0x21 );

			if ( found )
			{
				memcpy( capability, desc, 7 );
			}

			break;
		}

		selected = ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) &&
			( desc[2] == target->Interface.IFC_Num ) && ( ! desc[3] ) &&
			( desc[5] == BRIDGE_CLASS ) && ( ! desc[6] ) && ( ! desc[7] );
	}

	free( config );

	return ( found );
}

// --

static S32
SendPPM( struct USB2_Register *reg, U16 number, U8 code, U32 parameters )
{
	U8 command[8];

	memset( command, 0, sizeof( command ) );

	command[0] = code;
	command[2] = parameters;
	command[3] = parameters >> 8;
	command[4] = parameters >> 16;
	command[5] = parameters >> 24;

	return ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface, BRIDGE_SEND_PPM,
		0, number, command, sizeof( command ) ) == sizeof( command ) );
}

// --

static S32
ReadPPM( struct USB2_EPResource *resource, U8 *reply, U8 wanted )
{
	struct USB2_IORequest *io;

	U32 attempt;
	S32 error;

	io = resource->IORequests[0];

	for ( attempt = 0; attempt < 8; attempt++ )
	{
		io->io_Command = CMD_READ;
		io->io_Data = reply;
		io->io_Length = 64;
		io->io_TimeOut = LEGACY_TIMEOUT;
		io->io_AllowShortPackets = TRUE;

		error = DoIO( (PTR) io );

		io->io_Data = NULL;

		if ( error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( resource );
		}

		if ( ( error ) || ( io->io_Actual < 4 ) || ( io->io_Actual > 64 ) )
		{
			break;
		}

		if ( reply[0] != BRIDGE_NOTIFY_PPM )
		{
			continue;
		}

		if ( ( io->io_Actual < 8 ) || ( reply[1] ) || ( reply[2] ) || ( reply[3] ) ||
			( reply[5] != io->io_Actual - 8 ) )
		{
			break;
		}

		if ( reply[7] & wanted )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static enum PPMQueryResult
Query( struct USB2_Register *reg, struct USB2_EPResource *resource, U16 number, U8 command, U32 parameters,
	U8 expected, U8 *data, U32 connectors, U8 *actual )
{
	enum PPMQueryResult result;

	U8 reply[64];
	U8 connector;
	U8 status;
	U8 ack;

	if ( ( ! SendPPM( reg, number, command, parameters ) ) || ( ! ReadPPM( resource, reply, PPM_COMPLETED ) ) )
	{
		return ( PPM_QUERY_FAILED );
	}

	result = PPM_QUERY_FAILED;
	connector = reply[4] >> 1;
	status = reply[7] & ~PPM_BUSY;
	ack = 2;

	if ( ( ! ( reply[4] & 1 ) ) && ( ! reply[6] ) &&
		( ( ! connector ) || ( ( connector < 16 ) && ( connectors & ( 1U << connector ) ) ) ) )
	{
		ack = connector ? 3 : 2;

		if ( ( status == PPM_COMPLETED ) &&
			( command == PPM_GET_PDOS ? ( ( reply[5] <= expected ) && ( ! ( reply[5] % PPM_PDO_SIZE ) ) ) :
				( reply[5] == expected ) ) )
		{
			result = PPM_QUERY_OK;

			if ( actual )
			{
				*actual = reply[5];
			}

			if ( reply[5] )
			{
				memcpy( data, reply + 8, reply[5] );
			}
		}
		else if ( ( status == ( PPM_COMPLETED | PPM_ERROR ) ) && ( ! reply[5] ) )
		{
			result = PPM_QUERY_ERROR;
		}
	}

	// Acknowledging GET_ERROR_STATUS can clear the only copy of the saved error.
	if ( ( command == PPM_GET_ERROR_STATUS ) && ( result == PPM_QUERY_FAILED ) )
	{
		return ( PPM_QUERY_FAILED );
	}

	if ( ( ! SendPPM( reg, number, PPM_ACK, ack ) ) || ( ! ReadPPM( resource, reply, PPM_ACKNOWLEDGED ) ) ||
		( reply[4] ) || ( reply[5] ) || ( reply[6] ) || ( ( reply[7] & ~PPM_BUSY ) != PPM_ACKNOWLEDGED ) )
	{
		if ( result == PPM_QUERY_OK )
		{
			return ( PPM_QUERY_UNACKNOWLEDGED );
		}

		return ( PPM_QUERY_FAILED );
	}

	return ( result );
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

static void
ShowPPMError( U8 command, const U8 data[PPM_ERROR_STATUS_LENGTH] )
{
	U32 flags;
	U32 i;

	flags = data[0] | ( (U32) data[1] << 8 );

	fprintf( stderr, "PPM command 0x%02X failed (error information 0x%04X)\n", (unsigned) command, (unsigned) flags );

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
QueryWithErrors( struct USB2_Register *reg, struct USB2_EPResource *resource, U16 number, U8 command, U32 parameters,
	U8 expected, U8 *data, U32 connectors, U8 *actual )
{
	enum PPMQueryResult result;
	enum PPMQueryResult diagnostic;

	U8 details[PPM_ERROR_STATUS_LENGTH];

	result = Query( reg, resource, number, command, parameters, expected, data, connectors, actual );

	if ( result == PPM_QUERY_ERROR )
	{
		diagnostic = Query( reg, resource, number, PPM_GET_ERROR_STATUS, 0, sizeof( details ), details, connectors, NULL );

		if ( ( diagnostic == PPM_QUERY_OK ) || ( diagnostic == PPM_QUERY_UNACKNOWLEDGED ) )
		{
			ShowPPMError( command, details );

			if ( diagnostic == PPM_QUERY_UNACKNOWLEDGED )
			{
				fputs( "  Error status acknowledgment unconfirmed\n", stderr );
			}
		}
		else
		{
			fprintf( stderr, "PPM command 0x%02X failed (error details unavailable)\n", (unsigned) command );
		}
	}

	return ( result == PPM_QUERY_OK );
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

static void
ShowConnectorStatus( U32 connector, const U8 *data )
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
		printf( "  Request Data Object: 0x%02X%02X%02X%02X\n", data[7], data[6], data[5], data[4] );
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
ReadLocalPDO( struct USB2_Register *reg, struct USB2_EPResource *resource, U16 number, U32 connectors,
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

	if ( ! QueryWithErrors( reg, resource, number, PPM_CAPABILITY, 0, 16, data, connectors, NULL ) )
	{
		return ( FALSE );
	}

	if ( ! ( data[0] & PPM_PD_SUPPORTED ) )
	{
		fputs( "The Type-C Bridge does not advertise Power Delivery.\n", stderr );

		return ( FALSE );
	}

	if ( ! QueryWithErrors( reg, resource, number, PPM_CONNECTOR_CAPABILITY, connector, 2, data, connectors, NULL ) )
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
		if ( ! QueryWithErrors( reg, resource, number, PPM_STATUS, connector, PPM_STATUS_SIZE, data, connectors, NULL ) )
		{
			return ( FALSE );
		}

		if ( ! ( data[2] & PPM_STATUS_CONNECTED ) )
		{
			fprintf( stderr, "Connector %u must have a port partner to query advertised Source PDOs.\n", (unsigned) connector );

			return ( FALSE );
		}
	}

	return ( QueryWithErrors( reg, resource, number, PPM_GET_PDOS, parameters, expected, data, connectors, actual ) );
}

// --

static S32
ReadPartnerPDO( struct USB2_Register *reg, struct USB2_EPResource *resource, U16 number, U32 connectors,
	U32 parameters, U8 expected, U8 *data, U8 *actual )
{
	U32 connector;
	U8 status;
	S32 source;
	S32 provider;

	connector = parameters & 0x7f;

	if ( ! QueryWithErrors( reg, resource, number, PPM_STATUS, connector, PPM_STATUS_SIZE, data, connectors, NULL ) )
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

	return ( QueryWithErrors( reg, resource, number, PPM_GET_PDOS,
		parameters | PPM_PARTNER_PDOS, expected, data, connectors, actual ) );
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

static void
ShowPDOPage( U32 connector, U32 offset, const char *kind, const U8 *data, U8 length, S32 source )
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
Legacy_Bridge( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;

	U8 capability[7];
	U8 data[PPM_MAX_DATA];
	U32 connectors;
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

	if ( ! ReadCapability( target, capability ) )
	{
		return ( FALSE );
	}

	connectors = capability[4] | ( (U32) capability[5] << 8 );

	if ( ! argc )
	{
		printf( "Type-C Bridge %X.%02X, connector mask %04X, attributes %02X\n",
			capability[3], capability[2], (unsigned) connectors, capability[6] );

		return ( TRUE );
	}

	if ( ! ( capability[6] & BRIDGE_PPM ) )
	{
		return ( FALSE );
	}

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
				( ! Legacy_Number( argv[3], PPM_MAX_DATA / PPM_PDO_SIZE, &pdo_count ) ) || ( ! pdo_count ) ) )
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

	resource = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, target->Interface.IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In, TAG_END );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = ( resource->EndPointMax == 64 ) &&
		( QueryWithErrors( reg, resource, target->Interface.IFC_Num, PPM_ENABLE, 1, 0, NULL, connectors, NULL ) );

	if ( result )
	{
		if ( command == PPM_GET_PDOS )
		{
			parameters = connector | ( pdo_offset << PPM_PDO_OFFSET_SHIFT ) |
				( ( pdo_count - 1 ) << PPM_PDO_COUNT_SHIFT ) | ( source ? PPM_SOURCE_PDOS : 0 ) | source_caps;
			expected = pdo_count * PPM_PDO_SIZE;

			if ( partner )
			{
				result = ReadPartnerPDO( reg, resource, target->Interface.IFC_Num, connectors,
					parameters, expected, data, &actual );
			}
			else
			{
				result = ReadLocalPDO( reg, resource, target->Interface.IFC_Num, connectors,
					parameters, expected, data, &actual );
			}
		}
		else
		{
			result = QueryWithErrors( reg, resource, target->Interface.IFC_Num, command, connector, expected, data, connectors, NULL );
		}
	}

	USB2_EPRes_Release( resource );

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
				ShowPDOPage( connector, pdo_offset, kind, data, actual, source );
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
			ShowConnectorStatus( connector, data );
		}
	}

	return ( result );
}

// --
