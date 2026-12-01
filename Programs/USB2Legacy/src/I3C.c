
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

			if ( error == USB2Err_Host_Stall )
			{
				USB2_EPRes_Destall( resource );
			}

			if ( ( error ) || ( io->io_Actual < 4 ) || ( io->io_Actual > io->io_Length ) )
			{
				break;
			}

			printf( "I3C notification %02X code %04X\n", event[0], (unsigned) Word( event + 1 ) );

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
