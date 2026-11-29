
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include "SDRTest.h"
#include "../../../Drivers/SDR/src/OutputFile.h"

// --

S32
SDR_SaveIQ( const char *path, const U8 *samples, U32 bytes )
{
	BPTR file;
	const char *failure;
	S32 closed;
	S32 closeError;

	file = SDR_OpenOutput( path, &failure );

	if ( ! file )
	{
		Printf( "%s (%s)\n", failure, path );

		return ( FALSE );
	}

	failure = SDR_AppendOutput( file, samples, bytes, 0 );

	closed = Close( file );

	closeError = closed ? 0 : IoErr();

	if ( failure )
	{
		Printf( "%s (%s)\n", failure, path );
	}

	if ( ! closed )
	{
		PrintFault( closeError, path );
	}

	if ( ( failure ) || ( ! closed ) )
	{
		return ( FALSE );
	}

	Printf( "Saved %lu bytes of unsigned 8-bit I/Q to %s.\n", (unsigned long) bytes, path );

	return ( TRUE );
}

// --
