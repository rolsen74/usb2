
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "I3C.h"

// --

#define I3C_INITIALIZE_BUS 0x05
#define I3C_CLASS_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )
#define I3C_BUS_INITIALIZATION_STATUS 1
#define I3C_ADDRESS_CHANGE_STATUS 2
#define I3C_BUS_ERROR 3
#define I3C_CAP_HANDOFF 0x10
#define I3C_CAP_HOT_JOIN 0x20
#define I3C_CAP_IBI 0x40
#define I3C_CAP_AUTO_INIT 0x80

// --

static U32
Word( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) );
}

// --

U8 *
Legacy_I3CReadTable( struct USB2_Register *reg, U16 number, U8 request, U32 *size )
{
	U8 header[4];
	U8 *data;
	U32 length;

	if ( Legacy_Control( reg, I3C_CLASS_IN, request, 0, number, header, sizeof( header ) ) != sizeof( header ) )
	{
		return ( NULL );
	}

	length = Word( header );

	if ( ( length < sizeof( header ) ) || ( length & 3 ) )
	{
		return ( NULL );
	}

	data = malloc( length );

	if ( ! data )
	{
		return ( NULL );
	}

	if ( ( Legacy_Control( reg, I3C_CLASS_IN, request, 0, number, data, length ) != (S32) length ) ||
		( Word( data ) != length ) )
	{
		free( data );

		return ( NULL );
	}

	*size = length;

	return ( data );
}

// --

S32
Legacy_I3CReadCapabilities( struct USB2_Register *reg, U16 number, struct I3CCapabilities *capabilities )
{
	U8 *data;
	U32 length;
	U32 offset;
	U32 idx;
	S32 valid;

	*capabilities = (struct I3CCapabilities) { 0 };

	data = Legacy_I3CReadTable( reg, number, I3C_GET_CAPABILITY, &length );

	if ( ! data )
	{
		return ( FALSE );
	}

	capabilities->Basic = ( length == 4 ) && ( ! data[2] ) && ( data[3] == 0xff );
	capabilities->Role = data[2] & 3;
	capabilities->Partial = ( length < 40 ) || ( ! ( data[2] & 0x0c ) ) || ( data[2] & 0xf0 );
	valid = ( ! data[3] ) && ( capabilities->Role ) && ( length > 4 );

	if ( ( valid ) && ( capabilities->Role == I3C_CONTROLLER ) )
	{
		valid = length >= 28;

		if ( valid )
		{
			capabilities->DataType = ( data[2] >> 2 ) & 3;
			capabilities->ControllerFlags = data[6] & 0xf0;
			capabilities->Modes = data[24];
			capabilities->Rates = data[25] & 0x7f;

			for ( idx = 0; idx < 2; idx++ )
			{
				offset = 28 + idx * 4;

				if ( ( length >= offset + 4 ) && ( capabilities->Rates & ( 0x20U << idx ) ) )
				{
					capabilities->CustomRate[idx] = Word( data + offset ) | ( Word( data + offset + 2 ) << 16 );
				}
			}
		}
	}

	free( data );

	return ( ( valid ) || ( capabilities->Basic ) );
}

// --

static S32
ShowCapabilities( struct USB2_Register *reg, U16 number )
{
	struct I3CCapabilities capabilities;

	static const char *const roles[] = { NULL, "primary controller", "target", "secondary-controller-capable target" };
	static const char *const rates[] = { "2 MHz", "4 MHz", "6 MHz", "8 MHz", "up to 12.5 MHz" };
	static const char *const knowledge[] = { "unspecified", "known to controller", "unknown to controller", "supplied by host" };
	U32 idx;

	if ( ! Legacy_I3CReadCapabilities( reg, number, &capabilities ) )
	{
		fputs( "Could not read a valid I3C capability table.\n", stderr );

		return ( FALSE );
	}

	if ( capabilities.Basic )
	{
		puts( "No capability table. Assuming a basic I3C primary controller." );

		return ( TRUE );
	}

	printf( "I3C role: %s\n", roles[ capabilities.Role ] );

	if ( capabilities.Partial )
	{
		puts( "Partial capability table. Showing available fields." );
	}

	if ( capabilities.Role != I3C_CONTROLLER )
	{
		return ( TRUE );
	}

	printf( "Target knowledge: %s\n", knowledge[ capabilities.DataType ] );

	printf( "Bus initialization: %s\n",
		( capabilities.ControllerFlags & I3C_CAP_AUTO_INIT ) ? "automatic" : "software trigger" );

	printf( "Controller handoff: %s, Hot-Join: %s, in-band interrupts: %s\n",
		( capabilities.ControllerFlags & I3C_CAP_HANDOFF ) ? "supported" : "not advertised",
		( capabilities.ControllerFlags & I3C_CAP_HOT_JOIN ) ? "supported" : "not advertised",
		( capabilities.ControllerFlags & I3C_CAP_IBI ) ? "supported" : "not advertised" );

	printf( "Single-lane SDR: %s\n", ( capabilities.Modes & 1 ) ? "supported" : "not advertised" );

	if ( capabilities.Modes & 1 )
	{
		for ( idx = 0; idx < sizeof( rates ) / sizeof( *rates ); idx++ )
		{
			if ( capabilities.Rates & ( 1U << idx ) )
			{
				printf( "  SDR rate: %s\n", rates[idx] );
			}
		}

		for ( idx = 0; idx < 2; idx++ )
		{
			if ( capabilities.CustomRate[idx] )
			{
				printf( "  SDR UDR%u: %u kHz\n", (unsigned) idx + 1, (unsigned) capabilities.CustomRate[idx] );
			}
			else if ( capabilities.Rates & ( 0x20U << idx ) )
			{
				printf( "  SDR UDR%u: unavailable\n", (unsigned) idx + 1 );
			}
		}
	}

	printf( "Single-lane HDR-DDR: %s, HDR-TS: %s, HDR-BT: %s\n",
		( capabilities.Modes & 0x02 ) ? "advertised" : "not advertised",
		( capabilities.Modes & 0x04 ) ? "advertised" : "not advertised",
		( capabilities.Modes & 0x08 ) ? "advertised" : "not advertised" );

	return ( TRUE );
}

// --

static S32
SaveTable( struct USB2_Register *reg, U16 number, U8 request, const char *path )
{
	FILE *file;

	U8 *data;
	U32 length;
	U32 written;
	S32 result;

	data = Legacy_I3CReadTable( reg, number, request, &length );

	if ( ! data )
	{
		return ( FALSE );
	}

	result = FALSE;

	file = fopen( path, "wb" );

	if ( file )
	{
		written = fwrite( data, 1, length, file );

		result = ( fclose( file ) == 0 ) && ( written == length );
	}

	free( data );

	return ( result );
}

// --

static S32
ListTargets( struct USB2_Register *reg, U16 number, S32 details )
{
	U8 *data;
	const U8 *entry;
	U32 length;
	U32 offset;
	U8 type;

	data = Legacy_I3CReadTable( reg, number, I3C_GET_TARGETS, &length );

	if ( ! data )
	{
		return ( FALSE );
	}

	if ( ( data[2] ) || ( data[3] ) || ( ( length - 4 ) % I3C_TARGET_ENTRY_SIZE ) )
	{
		free( data );

		return ( FALSE );
	}

	for ( offset = 4; offset < length; offset += I3C_TARGET_ENTRY_SIZE )
	{
		entry = data + offset;
		type = entry[2] >> 4;

		if ( ! details )
		{
			printf( "0x%02X  %s\n", (unsigned) entry[0], type == 0 ? "I3C" : type == 1 ? "I2C" : "unknown type" );
		}
		else if ( type == 0 )
		{
			printf( "0x%02X  I3C  BCR 0x%02X  DCR 0x%02X\n",
				(unsigned) entry[0], (unsigned) entry[8], (unsigned) entry[9] );
		}
		else if ( type == 1 )
		{
			printf( "0x%02X  I2C  LVR 0x%02X\n", (unsigned) entry[0], (unsigned) entry[9] );
		}
		else
		{
			printf( "0x%02X  unknown type 0x%X\n", (unsigned) entry[0], (unsigned) type );
		}
	}

	free( data );

	return ( TRUE );
}

// --

static S32
ShowNotification( const U8 *event, U32 size )
{
	static const char *const types[] =
	{
		[I3C_BUS_INITIALIZATION_STATUS] = "bus initialization",
		[I3C_ADDRESS_CHANGE_STATUS] = "address change",
		[I3C_BUS_ERROR] = "bus error"
	};
	static const char *const codes[][5] =
	{
		[I3C_BUS_INITIALIZATION_STATUS] = { "successful", "could not enable bus",
			"discovery or address assignment failed", "target table update failed" },
		[I3C_ADDRESS_CHANGE_STATUS] = { "all addresses changed", "address change failed",
			"Hot-Join address assigned", "Hot-Join address assignment failed" },
		[I3C_BUS_ERROR] = { NULL, "incorrect CCC format", "incorrect transmitted data",
			"broadcast address NACK", "new controller failed to drive the bus" }
	};
	const char *type;
	const char *description;
	U8 kind;
	U32 code;

	kind = event[0];
	type = kind < sizeof( types ) / sizeof( *types ) ? types[kind] : NULL;

	if ( ( type ) && ( size != 4 ) )
	{
		fprintf( stderr, "Malformed I3C %s notification.\n", type );

		return ( FALSE );
	}

	code = Word( event + 1 );

	printf( "I3C notification %02X code %04X", (unsigned) kind, (unsigned) code );

	if ( type )
	{
		description = code < sizeof( codes[kind] ) / sizeof( *codes[kind] ) ? codes[kind][code] : NULL;

		printf( " (%s: %s)", type, description ? description : "reserved code" );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

static S32
Notify( struct USB2_Register *reg, U16 number, S32 initialize )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 capability[4];
	U8 event[64];
	U32 attempt;
	S32 result;
	S32 error;

	if ( initialize )
	{
		if ( ( Legacy_Control( reg, I3C_CLASS_IN, I3C_GET_CAPABILITY, 0, number, capability, sizeof( capability ) ) !=
			sizeof( capability ) ) || ( capability[3] ) || ( ( capability[2] & 3 ) != I3C_CONTROLLER ) ||
			( ( capability[2] & 12 ) != 4 && ( capability[2] & 12 ) != 12 ) )
		{
			return ( FALSE );
		}
	}

	resource = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_In, TAG_END );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = FALSE;

	if ( ( ! initialize ) || ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_INITIALIZE_BUS, 1, number, NULL, 0 ) == 0 ) )
	{
		io = resource->IORequests[0];

		for ( attempt = 0; attempt < 8; attempt++ )
		{
			io->io_Command = CMD_READ;
			io->io_Data = event;
			io->io_Length = resource->EndPointMax < sizeof( event ) ? resource->EndPointMax : sizeof( event );
			io->io_TimeOut = LEGACY_TIMEOUT;
			io->io_AllowShortPackets = TRUE;

			error = DoIO( (PTR) io );

			io->io_Data = NULL;

			if ( error == USB2Err_Host_Stall )
			{
				USB2_EPRes_Destall( resource );
			}

			if ( ( error ) || ( io->io_Actual < 4 ) || ( io->io_Actual > io->io_Length ) )
			{
				break;
			}

			if ( ! ShowNotification( event, io->io_Actual ) )
			{
				break;
			}

			if ( ( ! initialize ) || ( event[0] == I3C_BUS_INITIALIZATION_STATUS ) )
			{
				result = ( ! initialize ) || ( ( ! event[1] ) && ( ! event[2] ) );

				break;
			}
		}
	}

	USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
Legacy_I3C( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U16 number;

	number = target->Interface.IFC_Num;

	if ( argc == 1 )
	{
		if ( ! strcmp( argv[0], "capabilities" ) )
		{
			return ( ShowCapabilities( reg, number ) );
		}

		if ( ! strcmp( argv[0], "init" ) )
		{
			return ( Notify( reg, number, TRUE ) );
		}

		if ( ! strcmp( argv[0], "notify" ) )
		{
			return ( Notify( reg, number, FALSE ) );
		}
		if ( ! strcmp( argv[0], "targets" ) )
		{
			return ( ListTargets( reg, number, FALSE ) );
		}

		if ( ! strcmp( argv[0], "target-details" ) )
		{
			return ( ListTargets( reg, number, TRUE ) );
		}

		if ( ! strcmp( argv[0], "buffer-available" ) )
		{
			U32 size;

			if ( ! Legacy_I3CBufferAvailable( reg, number, &size ) )
			{
				return ( FALSE );
			}

			printf( "I3C buffer available: %u bytes\n", (unsigned) size );

			return ( TRUE );
		}
	}
	else if ( argc == 2 )
	{
		if ( ! strcmp( argv[0], "capabilities" ) )
		{
			return ( SaveTable( reg, number, I3C_GET_CAPABILITY, argv[1] ) );
		}

		if ( ! strcmp( argv[0], "targets" ) )
		{
			return ( SaveTable( reg, number, I3C_GET_TARGETS, argv[1] ) );
		}
	}
	else if ( ( argc == 4 ) && ( ! strcmp( argv[0], "exchange" ) ) )
	{
		return ( Legacy_ExchangeFiles( reg, target, argc - 1, argv + 1, 0 ) );
	}

	return ( Legacy_I3CPrivate( reg, target, argc, argv ) );
}

// --
