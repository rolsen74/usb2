
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TypeC.h"

// --

S32
UCSI_Status( struct UCSI *ucsi, U32 connector, U32 *status, U32 *rdo )
{
	S32 result;

	if ( ( ! connector ) || ( connector > ucsi->Connectors ) )
	{
		return ( UCSI_UNAVAILABLE );
	}

	result = UCSI_Command( ucsi, 0x12 | ( connector << 16 ) );

	if ( result )
	{
		return ( result );
	}

	if ( ucsi->Length < 8 )
	{
		return ( UCSI_PROTOCOL );
	}

	*status = UCSI_ReadLE( ucsi->Response + 2, 2 );
	*rdo = 0;

	if ( ( ( *status & 15 ) == 11 ) && ( ucsi->Features & 16 ) )
	{
		*rdo = UCSI_ReadLE( ucsi->Response + 4, 4 );
	}

	return ( UCSI_OK );
}

// --
