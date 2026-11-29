
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include "OutputFile.h"

// --

BPTR
SDR_OpenOutput( const char *path, const char **failure )
{
	BPTR file;
	S64 size;

	*failure = NULL;

	// Reserve the file before checking its size. READWRITE preserves existing data.
	file = Open( path, MODE_READWRITE );

	if ( ! file )
	{
		*failure = "Could not open the output file.";

		return ( 0 );
	}

	if ( ! ChangeMode( CHANGE_FH, file, CHANGE_MODE_EXCLUSIVE ) )
	{
		*failure = "Could not reserve the output file for exclusive writing.";

		goto bailout;
	}

	size = GetFileSize( file );

	if ( size )
	{
		*failure = ( size < 0 ) ? "Could not check the output file size." : "The output file already contains data.";

		goto bailout;
	}

	return ( file );

bailout:
	Close( file );

	return ( 0 );
}

// --
