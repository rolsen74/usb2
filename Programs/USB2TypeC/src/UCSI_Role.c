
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
UCSI_Role( struct UCSI *ucsi, U32 connector, S32 source )
{
	U32 rdo;
	U32 status;
	U32 role;
	S32 result;

	result = UCSI_Status( ucsi, connector, &status, &rdo );

	if ( result )
	{
		return ( result );
	}

	if ( ( status & 15 ) != 11 )
	{
		return ( UCSI_UNAVAILABLE );
	}

	if ( ( ( status & 16 ) != 0 ) == source )
	{
		return ( UCSI_OK );
	}

	role = source ? 1 : 2;

	result = UCSI_Command( ucsi, 0x0b | ( connector << 16 ) | ( ( role | 4 ) << 23 ) );

	if ( result )
	{
		return ( result );
	}

	result = UCSI_Status( ucsi, connector, &status, &rdo );

	if ( result )
	{
		return ( result );
	}

	return ( ( ( status & 15 ) == 11 ) && ( ( ( status & 16 ) != 0 ) == source ) ? UCSI_OK : UCSI_UNAVAILABLE );
}

// --
