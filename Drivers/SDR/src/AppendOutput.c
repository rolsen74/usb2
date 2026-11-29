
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

const char *
SDR_AppendOutput( BPTR file, const U8 *data, U32 bytes, U64 completeBytes )
{
	if ( Write( file, data, bytes ) == (S32) bytes )
	{
		return ( NULL );
	}

	// Keep the last complete block even if Write failed after changing the file.
	ChangeFileSize( file, (S64) completeBytes, OFFSET_BEGINNING );

	if ( GetFileSize( file ) != (S64) completeBytes )
	{
		return ( "Could not restore the output file after a write failure. It may contain an incomplete block." );
	}

	return ( "Could not write the complete output block." );
}

// --
