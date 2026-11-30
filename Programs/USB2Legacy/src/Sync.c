
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

static S32
Transfer( struct USB2_Register *reg, U32 number, U8 endpoint, U8 *buffer, U32 size, S32 read )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	S32 error;
	S32 actual;

	resource = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EndPointNr, endpoint, USB2Tag_EPRes_EPType, EPATT_Type_Bulk, TAG_END );

	if ( ! resource )
	{
		return ( -1 );
	}

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Length = size;
	io->io_Data = buffer;
	io->io_AllowShortPackets = read;
	io->io_TimeOut = LEGACY_TIMEOUT;

	error = DoIO( (PTR) io );

	actual = ( ( ! error ) && ( io->io_Actual <= size ) &&
		( ( read ) || ( io->io_Actual == size ) ) ) ? (S32) io->io_Actual : -1;

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	USB2_EPRes_Release( resource );

	return ( actual );
}

// --

S32
Legacy_ExchangeFiles( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv, U32 pair )
{
	FILE *file;

	U8 *buffer;
	U32 limit;
	U32 size;
	S32 actual;
	S32 success;

	if ( ( argc < 3 ) || ( argc > 4 ) || ( ! Legacy_Number( argv[2], LEGACY_LIMIT, &limit ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! target->InputCount ) || ( ! target->OutputCount ) )
	{
		return ( FALSE );
	}

	if ( ( argc == 4 ) && ( ! Legacy_Number( argv[3], 15, &pair ) ) )
	{
		return ( FALSE );
	}

	if ( ( pair >= target->InputCount ) || ( pair >= target->OutputCount ) )
	{
		return ( FALSE );
	}

	buffer = malloc( LEGACY_LIMIT + 1 );

	if ( ! buffer )
	{
		return ( FALSE );
	}

	success = FALSE;

	if ( strcmp( argv[0], "-" ) )
	{
		file = fopen( argv[0], "rb" );

		if ( ! file )
		{
			goto bailout;
		}

		size = fread( buffer, 1, LEGACY_LIMIT + 1, file );
		actual = ferror( file );

		fclose( file );

		if ( ( actual ) || ( ! size ) || ( size > LEGACY_LIMIT ) )
		{
			goto bailout;
		}

		if ( Transfer( reg, target->Interface.IFC_Num, target->Outputs[pair], buffer, size, FALSE ) != (S32) size )
		{
			goto bailout;
		}
	}

	if ( limit )
	{
		actual = Transfer( reg, target->Interface.IFC_Num, target->Inputs[pair], buffer, limit, TRUE );

		if ( actual < 0 )
		{
			goto bailout;
		}

		file = fopen( argv[1], "wb" );

		if ( ! file )
		{
			goto bailout;
		}

		size = fwrite( buffer, 1, actual, file );

		if ( ( fclose( file ) ) || ( size != (U32) actual ) )
		{
			goto bailout;
		}
	}

	success = TRUE;

bailout:
	free( buffer );

	return ( success );
}

// --

S32
Legacy_Sync( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	U16 interface;
	U32 pair;
	S32 result;

	pair = ( target->InputCount > 1 ) && ( target->OutputCount > 1 );

	if ( target->Protocol == 2 )
	{
		if ( ! Legacy_PalmOpen( reg, target, argc == 3 ) )
		{
			return ( FALSE );
		}

		result = Legacy_ExchangeFiles( reg, target, argc, argv,
			( target->InputCount > 1 ) && ( target->OutputCount > 1 ) );

		Legacy_PalmClose( reg );

		return ( result );
	}

	interface = target->Interface.IFC_Num;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface, 0x22, 1, interface, NULL, 0 ) < 0 )
	{
		return ( FALSE );
	}

	return ( Legacy_ExchangeFiles( reg, target, argc, argv, pair ) );
}

// --
