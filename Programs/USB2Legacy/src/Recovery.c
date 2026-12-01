
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define RECOVERY_CAPABILITIES 34
#define RECOVERY_IDENTITY 35
#define RECOVERY_DEVICE_STATUS 36
#define RECOVERY_CONFIGURATION 38
#define RECOVERY_STATUS 39
#define RECOVERY_HW_STATUS 40
#define RECOVERY_INDIRECT_STATUS 42
#define RECOVERY_CAP_INDIRECT ( 1U << 5 )
#define RECOVERY_CAP_HW_STATUS ( 1U << 9 )

// --

static const char * const RecoveryPhases[16] =
{
	[0x0] = "Outside recovery mode",
	[0x1] = "Waiting for recovery image",
	[0x2] = "Booting recovery image",
	[0x3] = "Recovery succeeded",
	[0xc] = "Recovery failed",
	[0xd] = "Recovery image authentication failed",
	[0xe] = "Could not enter recovery mode",
	[0xf] = "Invalid component address space"
};

static const char * const RecoveryImages[] =
{
	"no operation",
	"memory window",
	"on-device C-image"
};

static const char * const RecoveryCapabilities[] =
{
	"Device identification",
	"Forced recovery",
	"Management reset",
	"Device reset",
	"Device status",
	"Recovery memory access",
	"Local C-image",
	"Push C-image",
	"Interface isolation",
	"Hardware status",
	"Vendor command",
	"Flashless boot",
	"FIFO component memory space"
};

static const char * const IndirectRegions[8] =
{
	"recovery code (read/write)",
	"log (read-only)",
	"reserved",
	"reserved",
	"vendor (write-only)",
	"vendor (read/write)",
	"vendor (read-only)",
	"unsupported"
};

// --

static U16
Read16( const U8 *data )
{
	return ( (U16) data[0] | ( (U16) data[1] << 8 ) );
}

// --

static S32
DescribeRecoveryStatus( const U8 *data, U32 size )
{
	U8 phase;

	if ( size != 2 )
	{
		fprintf( stderr, "RECOVERY_STATUS returned %lu bytes, expected 2.\n", (unsigned long) size );

		return ( FALSE );
	}

	phase = data[0] & 15;

	printf( "Recovery phase 0x%X (%s), image index %u, vendor status 0x%02X\n",
		(unsigned) phase, RecoveryPhases[phase] ? RecoveryPhases[phase] : "Reserved",
		(unsigned) ( data[0] >> 4 ), (unsigned) data[1] );

	return ( TRUE );
}

// --

static S32
ValidCapabilities( const U8 *data, S32 size )
{
	return ( ( size == 15 ) && ( memcmp( data, "OCP RECV", 8 ) == 0 ) );
}

// --

static S32
DescribeCapabilities( const U8 *data, U32 size )
{
	U16 capabilities;
	U32 count;
	U32 bit;

	if ( ! ValidCapabilities( data, size ) )
	{
		return ( FALSE );
	}

	capabilities = Read16( data + 10 );

	printf( "Recovery protocol %u.%u, capabilities 0x%04X, memory regions %u\n",
		(unsigned) data[8], (unsigned) data[9], (unsigned) capabilities, (unsigned) data[12] );

	if ( ( data[8] != 1 ) || ( data[9] > 1 ) )
	{
		return ( TRUE );
	}

	count = data[9] ? sizeof( RecoveryCapabilities ) / sizeof( *RecoveryCapabilities ) : 11;

	for ( bit = 0; bit < count; bit++ )
	{
		if ( capabilities & ( 1U << bit ) )
		{
			printf( "  %s\n", RecoveryCapabilities[bit] );
		}
	}

	printf( "Maximum response time: 2^%u microseconds\n", (unsigned) data[13] );

	if ( data[14] )
	{
		printf( "Heartbeat period: 2^%u microseconds\n", (unsigned) data[14] );
	}
	else
	{
		puts( "Heartbeat period: unsupported" );
	}

	return ( TRUE );
}

// --

static void
ShowTemperature( U8 temperature )
{
	if ( temperature <= 0x7e )
	{
		printf( "Composite temperature %u C\n", (unsigned) temperature );
	}
	else if ( temperature == 0x7f )
	{
		puts( "Composite temperature 127 C or higher" );
	}
	else if ( temperature == 0x80 )
	{
		puts( "Composite temperature unavailable or stale" );
	}
	else if ( temperature == 0x81 )
	{
		puts( "Composite temperature sensor failed" );
	}
	else if ( temperature < 0xc4 )
	{
		printf( "Composite temperature reserved encoding 0x%02X\n", (unsigned) temperature );
	}
	else if ( temperature == 0xc4 )
	{
		puts( "Composite temperature -60 C or lower" );
	}
	else
	{
		printf( "Composite temperature %d C\n", (int) temperature - 256 );
	}
}

// --

static S32
DescribeHardwareStatus( const U8 *data, U32 size )
{
	U32 idx;

	if ( ( size < 4 ) || ( size > 255 ) )
	{
		fprintf( stderr, "Invalid HW_STATUS reply length (%lu bytes).\n", (unsigned long) size );

		return ( FALSE );
	}

	if ( data[3] != size - 4 )
	{
		fprintf( stderr, "HW_STATUS declares %u vendor bytes but returned %lu.\n",
			(unsigned) data[3], (unsigned long) ( size - 4 ) );

		return ( FALSE );
	}

	printf( "Hardware status 0x%02X%s%s%s, vendor flags 0x%02X\n", (unsigned) data[0],
		( data[0] & 1 ) ? ", critical temperature" : "",
		( data[0] & 2 ) ? ", soft error" : "",
		( data[0] & 4 ) ? ", fatal error" : "", (unsigned) data[1] );

	ShowTemperature( data[2] );

	if ( size > 4 )
	{
		fputs( "Vendor hardware status:", stdout );

		for ( idx = 4; idx < size; idx++ )
		{
			printf( " %02X", (unsigned) data[idx] );
		}

		putchar( '\n' );
	}

	return ( TRUE );
}

// --

static S32
DescribeIndirectStatus( const U8 *data, U32 size )
{
	U32 window;
	U8 region;

	if ( size != 6 )
	{
		fprintf( stderr, "INDIRECT_STATUS returned %lu bytes, expected 6.\n", (unsigned long) size );

		return ( FALSE );
	}

	region = data[1] & 7;
	window = data[2] | ( (U32) data[3] << 8 ) | ( (U32) data[4] << 16 ) | ( (U32) data[5] << 24 );

	printf( "Indirect status 0x%02X%s%s%s%s%s\n", (unsigned) data[0],
		( data[0] & 1 ) ? ", window wrapped" : "",
		( data[0] & 2 ) ? ", write to read-only region" : "",
		( data[0] & 4 ) ? ", polling acknowledgment" : "",
		( data[0] & 8 ) ? ", polling error" : "",
		( data[0] & 16 ) ? ", read from write-only region" : "" );

	printf( "Indirect region type %u (%s), reported window size %u four-byte units\n",
		(unsigned) region, IndirectRegions[region], (unsigned) window );

	if ( region != 7 )
	{
		puts( ( data[1] & 8 ) ? "Polling required" : "Polling not required" );
	}

	return ( TRUE );
}

// --

static S32
DescribeConfiguration( const U8 *data, U32 size )
{
	if ( size != 3 )
	{
		fprintf( stderr, "RECOVERY_CTRL returned %lu bytes, expected 3.\n", (unsigned long) size );

		return ( FALSE );
	}

	printf( "Recovery component memory space %u, image selector 0x%02X (%s)\n", (unsigned) data[0],
		(unsigned) data[1], data[1] < sizeof( RecoveryImages ) / sizeof( *RecoveryImages ) ? RecoveryImages[data[1]] : "reserved" );

	return ( TRUE );
}

// --

static S32
DescribeIdentity( const U8 *data, U32 size )
{
	U32 idx;

	if ( ( size < 24 ) || ( size > 255 ) || ( data[1] != size - 24 ) )
	{
		return ( FALSE );
	}

	printf( "Device identity type 0x%02X\n", (unsigned) data[0] );

	if ( ! data[0] )
	{
		printf( "PCI vendor %04X, device %04X, subsystem vendor %04X, subsystem %04X, revision %02X\n",
			(unsigned) Read16( data + 2 ), (unsigned) Read16( data + 4 ),
			(unsigned) Read16( data + 6 ), (unsigned) Read16( data + 8 ), (unsigned) data[10] );
	}
	else if ( data[0] == 2 )
	{
		fputs( "UUID ", stdout );

		for ( idx = 0; idx < 16; idx++ )
		{
			if ( ( idx == 4 ) || ( idx == 6 ) || ( idx == 8 ) || ( idx == 10 ) )
			{
				putchar( '-' );
			}

			printf( "%02X", (unsigned) data[2 + idx] );
		}

		putchar( '\n' );
	}
	else
	{
		for ( idx = 2; idx < size; idx++ )
		{
			printf( "%02X%s", (unsigned) data[idx], idx + 1 == size ? "\n" : " " );
		}

		return ( TRUE );
	}

	if ( size > 24 )
	{
		fputs( "Vendor string ", stdout );

		for ( idx = 24; idx < size; idx++ )
		{
			if ( ( data[idx] >= 0x20 ) && ( data[idx] <= 0x7e ) && ( data[idx] != '\\' ) )
			{
				putchar( data[idx] );
			}
			else
			{
				printf( "\\x%02X", (unsigned) data[idx] );
			}
		}

		putchar( '\n' );
	}

	return ( TRUE );
}

// --

static S32
Describe( U16 command, const U8 *data, U32 size )
{
	static const char *const states[16] =
	{
		[0x0] = "status pending",
		[0x1] = "healthy",
		[0x2] = "device error",
		[0x3] = "ready for recovery image",
		[0x4] = "recovery pending",
		[0x5] = "running recovery image",
		[0xe] = "boot failure",
		[0xf] = "fatal error"
	};
	static const char *const errors[] =
	{
		"none", "unsupported command or write", "unsupported parameter", "write length error", "CRC error"
	};
	const char *state;
	const char *error;
	U32 idx;

	if ( command == RECOVERY_STATUS )
	{
		return ( DescribeRecoveryStatus( data, size ) );
	}

	if ( command == RECOVERY_CAPABILITIES )
	{
		return ( DescribeCapabilities( data, size ) );
	}

	if ( command == RECOVERY_IDENTITY )
	{
		return ( DescribeIdentity( data, size ) );
	}

	if ( ( size < 7 ) || ( size > 255 ) || ( data[6] != size - 7 ) )
	{
		return ( FALSE );
	}

	state = data[0] < sizeof( states ) / sizeof( *states ) ? states[data[0]] : NULL;
	error = data[1] < sizeof( errors ) / sizeof( *errors ) ? errors[data[1]] : NULL;

	printf( "State 0x%02X", (unsigned) data[0] );

	if ( state )
	{
		printf( " (%s)", state );
	}

	printf( ", protocol error 0x%02X", (unsigned) data[1] );

	if ( error )
	{
		printf( " (%s)", error );
	}

	printf( ", recovery reason 0x%04X, heartbeat %u\n",
		(unsigned) Read16( data + 2 ), (unsigned) Read16( data + 4 ) );

	for ( idx = 7; idx < size; idx++ )
	{
		printf( "%02X%s", (unsigned) data[idx], idx + 1 == size ? "\n" : " " );
	}

	return ( TRUE );
}

// --

static S32
ReadCommand( struct USB2_Register *reg, const struct LegacyTarget *target, U16 command, U8 *data, U16 limit )
{
	return ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, 0,
		command, target->Interface.IFC_Num, data, limit ) );
}

// --

S32
Legacy_Recovery( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U8 desc[10];
	U8 *data;
	U16 command;
	U16 required;
	U16 limit;
	S32 actual;
	S32 result;

	command = RECOVERY_CAPABILITIES;
	required = 0;

	if ( argc == 1 )
	{
		if ( ! strcmp( argv[0], "identity" ) )
		{
			command = RECOVERY_IDENTITY;
		}
		else if ( ! strcmp( argv[0], "status" ) )
		{
			command = RECOVERY_DEVICE_STATUS;
		}
		else if ( ! strcmp( argv[0], "configuration" ) )
		{
			command = RECOVERY_CONFIGURATION;
		}
		else if ( ! strcmp( argv[0], "recovery-status" ) )
		{
			command = RECOVERY_STATUS;
		}
		else if ( ! strcmp( argv[0], "hardware-status" ) )
		{
			command = RECOVERY_HW_STATUS;
			required = RECOVERY_CAP_HW_STATUS;
		}
		else if ( ! strcmp( argv[0], "indirect-status" ) )
		{
			command = RECOVERY_INDIRECT_STATUS;
			required = RECOVERY_CAP_INDIRECT;
		}
		else if ( strcmp( argv[0], "capabilities" ) )
		{
			return ( FALSE );
		}
	}
	else if ( argc )
	{
		return ( FALSE );
	}

	if ( ! Legacy_FunctionDescriptor( target, desc, sizeof( desc ) ) )
	{
		return ( FALSE );
	}

	limit = Read16( desc + 6 );

	if ( limit < 24 )
	{
		return ( FALSE );
	}

	data = malloc( limit );

	if ( ! data )
	{
		return ( FALSE );
	}

	result = FALSE;

	if ( required )
	{
		actual = ReadCommand( reg, target, RECOVERY_CAPABILITIES, data, limit );

		if ( ! ValidCapabilities( data, actual ) )
		{
			fputs( "Could not read valid OCP recovery capabilities.\n", stderr );

			goto bailout;
		}

		if ( ! ( Read16( data + 10 ) & required ) )
		{
			fputs( command == RECOVERY_HW_STATUS ? "The device does not advertise HW_STATUS support.\n" :
				"The device does not advertise indirect memory-window support.\n", stderr );

			goto bailout;
		}
	}

	actual = ReadCommand( reg, target, command, data, limit );

	if ( command == RECOVERY_CONFIGURATION )
	{
		if ( actual < 0 )
		{
			fputs( "RECOVERY_CTRL control read failed.\n", stderr );
		}
		else
		{
			result = DescribeConfiguration( data, actual );
		}
	}
	else if ( command == RECOVERY_HW_STATUS )
	{
		if ( actual < 0 )
		{
			fputs( "HW_STATUS control read failed.\n", stderr );
		}
		else
		{
			result = DescribeHardwareStatus( data, actual );
		}
	}
	else if ( command == RECOVERY_INDIRECT_STATUS )
	{
		if ( actual < 0 )
		{
			fputs( "INDIRECT_STATUS control read failed.\n", stderr );
		}
		else
		{
			result = DescribeIndirectStatus( data, actual );
		}
	}
	else if ( ( command == RECOVERY_STATUS ) && ( actual < 0 ) )
	{
		fputs( "RECOVERY_STATUS control read failed.\n", stderr );
	}
	else if ( ( actual > 0 ) || ( ( command == RECOVERY_STATUS ) && ( actual == 0 ) ) )
	{
		result = Describe( command, data, actual );
	}

bailout:

	free( data );

	return ( result );
}

// --
