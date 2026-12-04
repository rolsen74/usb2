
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

U32
Legacy_I3CWord( const U8 *data )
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

	length = Legacy_I3CWord( header );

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
		( Legacy_I3CWord( data ) != length ) )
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
	capabilities->Usable = capabilities->Basic;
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
			capabilities->I2CRates = data[16] & 0x3f;
			capabilities->MIPIMinor = Legacy_I3CWord( data + 8 );
			capabilities->MIPIMajor = Legacy_I3CWord( data + 10 );
			capabilities->DisCoMinor = Legacy_I3CWord( data + 12 );
			capabilities->DisCoMajor = Legacy_I3CWord( data + 14 );
			capabilities->PendingRead = data[7];
			capabilities->Usable = ( capabilities->DataType ) && ( ! ( data[2] & 0xf0 ) );

			capabilities->I2CCustomRate[0] = Legacy_I3CWord( data + 18 );
			capabilities->I2CCustomRate[1] = Legacy_I3CWord( data + 20 );

			capabilities->I2CCustomRate[2] = Legacy_I3CWord( data + 22 );

			for ( idx = 0; idx < 2; idx++ )
			{
				offset = 28 + idx * 4;

				if ( ( length >= offset + 4 ) && ( capabilities->Rates & ( 0x20U << idx ) ) )
				{
					capabilities->CustomRate[idx] = Legacy_I3CDWord( data + offset );
				}
			}
		}
	}

	free( data );

	return ( ( valid ) || ( capabilities->Basic ) );
}

// --

static S32
ShowCapabilities( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct I3CCapabilities capabilities;

	static const char *const roles[] = { NULL, "primary controller", "target", "secondary-controller-capable target" };
	static const char *const rates[] = { "2 MHz", "4 MHz", "6 MHz", "8 MHz", "up to 12.5 MHz" };
	static const char *const knowledge[] = { "unspecified", "known to controller", "unknown to controller", "previously supplied by host" };
	U32 idx;

	if ( ! Legacy_I3CReadCapabilities( reg, target->Interface.IFC_Num, &capabilities ) )
	{
		fputs( "Could not read a valid I3C capability table.\n", stderr );

		return ( FALSE );
	}

	if ( target->I3CVersion )
	{
		printf( "USB I3C version 0x%04X, attributes 0x%04X\n", target->I3CVersion, target->I3CAttributes );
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

	printf( "MIPI I3C %u.%u, DisCo %u.%u, I2C rates 0x%02X, pending-read flags 0x%02X\n",
		capabilities.MIPIMajor, capabilities.MIPIMinor, capabilities.DisCoMajor,
		capabilities.DisCoMinor, capabilities.I2CRates, capabilities.PendingRead );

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

S32
Legacy_I3CListTargets( struct USB2_Register *reg, U16 number, S32 details )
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

		if ( details )
		{
			printf( "  change %u", entry[2] & 15 );

			if ( ( ! type ) && ( entry[3] & 2 ) )
			{
				printf( ", PID %02X%02X%02X%02X%02X%02X",
					entry[15], entry[14], entry[13], entry[12], entry[11], entry[10] );
			}

			putchar( '\n' );
		}
	}

	free( data );

	return ( TRUE );
}

// --

static S32
ValidInvocation( int argc, char **argv )
{
	static const struct
	{
		const char *Name;
		int Min;
		int Max;
	} commands[] =
	{
		{ "reset", 1, 1 }, { "capabilities", 1, 2 }, { "notify", 1, 1 },
		{ "watch", 1, 1 }, { "targets", 1, 2 }, { "target-details", 1, 1 },
		{ "buffer-available", 1, 1 }, { "exchange", 4, 4 }, { "vendor", 4, 4 },
		{ "read", 4, 4 }, { "write", 3, 3 }, { "transfer", 4, 0 }, { "bus", 4, 0 },
		{ "abort", 1, 1 }, { "cancel", 1, 1 }, { "resume", 1, 1 }, { "drain", 1, 1 },
		{ "raw-finish", 1, 1 }, { "init", 1, 1 }, { "retry-init", 1, 1 }, { "init-table", 2, 3 },
		{ "retry-init-table", 2, 3 }, { "discover", 1, 1 }, { "address", 3, 3 },
		{ "target-config", 4, 4 }, { "target-config-clear", 2, 2 }, { "credits", 4, 4 },
		{ "credits-drain", 2, 2 }, { "feature", 3, 3 }, { "handoff", 3, 3 }
	};
	U32 index;

	if ( ! argc )
	{
		return ( FALSE );
	}

	for ( index = 0; index < sizeof( commands ) / sizeof( *commands ); index++ )
	{
		if ( ! strcmp( commands[index].Name, argv[0] ) )
		{
			return ( argc >= commands[index].Min && ( ! commands[index].Max || argc <= commands[index].Max ) );
		}
	}

	return ( FALSE );
}

// --

S32
Legacy_I3C( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	U16 number;

	if ( ! ValidInvocation( argc, argv ) )
	{
		return ( FALSE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "reset" ) ) )
	{
		return ( Legacy_I3CPrepare( reg, target, TRUE ) );
	}

	if ( ( ! strcmp( argv[0], "transfer" ) ) || ( ! strcmp( argv[0], "read" ) ) ||
		( ! strcmp( argv[0], "write" ) ) || ( ! strcmp( argv[0], "bus" ) ) )
	{
		return ( Legacy_I3CPrivate( reg, target, argc, argv ) );
	}

	if ( ! Legacy_I3CPrepare( reg, target, FALSE ) )
	{
		return ( FALSE );
	}

	number = target->Interface.IFC_Num;

	if ( argc == 1 )
	{
		if ( ! strcmp( argv[0], "capabilities" ) )
		{
			return ( ShowCapabilities( reg, target ) );
		}

		if ( ! strcmp( argv[0], "notify" ) )
		{
			return ( Legacy_I3CWatch( reg, target, FALSE ) );
		}
		if ( ! strcmp( argv[0], "targets" ) )
		{
			return ( Legacy_I3CListTargets( reg, number, FALSE ) );
		}

		if ( ! strcmp( argv[0], "target-details" ) )
		{
			return ( Legacy_I3CListTargets( reg, number, TRUE ) );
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
	else if ( ( argc == 4 ) && ( ( ! strcmp( argv[0], "exchange" ) ) || ( ! strcmp( argv[0], "vendor" ) ) ) )
	{
		return ( Legacy_I3CRaw( reg, target, argv + 1, ! strcmp( argv[0], "vendor" ) ) );
	}

	return ( Legacy_I3CControlCommand( reg, target, argc, argv ) );
}

// --
