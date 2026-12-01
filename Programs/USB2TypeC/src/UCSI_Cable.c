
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
UCSI_Cable( struct UCSI *ucsi, U32 connector, struct UCSICable *cable )
{
	U32 speed;
	U8 flags;
	S32 result;

	if ( ( ! connector ) || ( connector > ucsi->Connectors ) )
	{
		return ( UCSI_UNAVAILABLE );
	}

	if ( ! ( ucsi->Features & ( 1U << 5 ) ) )
	{
		return ( UCSI_UNSUPPORTED );
	}

	result = UCSI_Command( ucsi, 0x11 | ( connector << 16 ) );

	if ( result )
	{
		return ( result );
	}

	if ( ucsi->Length != 5 )
	{
		return ( UCSI_PROTOCOL );
	}

	speed = UCSI_ReadLE( ucsi->Response, 2 );

	flags = ucsi->Response[3];
	cable->Speed = speed >> 2;
	cable->SpeedUnit = speed & 3;
	cable->CurrentMa = ucsi->Response[2] * 50U;
	cable->VBUS = ( flags & 1 ) != 0;
	cable->Active = ( flags & 2 ) != 0;
	cable->ConfigurableDirection = ( flags & 4 ) != 0;
	cable->Plug = ( flags >> 3 ) & 3;
	cable->AltModes = ( ( cable->Active ) && ( flags & 0x20 ) );
	cable->Latency = ucsi->Response[4] & 15;

	return ( UCSI_OK );
}

// --
