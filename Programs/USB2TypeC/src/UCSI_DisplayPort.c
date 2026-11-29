
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TypeC.h"

// --

#define DP_SVID 0xff01

// --

S32
UCSI_GetMode( struct UCSI *ucsi, U32 connector, U32 partner, U32 index )
{
	S32 result;

	result = UCSI_Command( ucsi, 0x0c | ( partner << 16 ) | ( connector << 24 ) | ( (U64) index << 32 ) );

	if ( ( ! result ) && ( ucsi->Length ) && ( ucsi->Length != 6 ) )
	{
		return ( UCSI_PROTOCOL );
	}

	return ( result );
}

// --

static U32
PinMask( U32 mode, S32 source )
{
	U32 shift;

	// A captive plug advertises the pin assignment of the opposite port role.
	shift = ( ( ( mode & 0x40 ) != 0 ) == source ) ? 8 : 16;

	return ( ( mode >> shift ) & 0xff );
}

// --

static S32
PartnerSupports( struct UCSI *ucsi, U32 connector, U32 pins )
{
	U32 mode;
	U32 index;
	S32 result;

	for( index = 0; index < 128; index++ )
	{
		result = UCSI_GetMode( ucsi, connector, 1, index );

		if ( result )
		{
			return ( result );
		}

		if ( ! ucsi->Length )
		{
			break;
		}

		if ( UCSI_ReadLE( ucsi->Response, 2 ) == DP_SVID )
		{
			mode = UCSI_ReadLE( ucsi->Response + 2, 4 );

			if ( ( mode & 1 ) && ( PinMask( mode, 0 ) & pins ) )
			{
				return ( UCSI_OK );
			}
		}
	}

	return ( UCSI_UNAVAILABLE );
}

// --

static S32
CurrentMode( struct UCSI *ucsi, U32 connector, U32 index, S32 *active )
{
	U32 offset;
	S32 result;

	result = UCSI_Command( ucsi, 0x0e | ( connector << 16 ) );

	if ( result )
	{
		return ( result );
	}

	*active = 0;

	for( offset = 0; offset < ucsi->Length; offset++ )
	{
		if ( ucsi->Response[offset] == index )
		{
			*active = 1;
		}
	}

	return ( UCSI_OK );
}

// --

S32
UCSI_DisplayPort( struct UCSI *ucsi, U32 connector, U32 index, U32 pins )
{
	U32 mode;
	U32 rdo;
	U32 status;
	S32 active;
	S32 result;

	if ( ( ( ucsi->Features & 12 ) != 12 ) || ( index >= ucsi->AltModes ) ||
		( index >= 128 ) || ( ( pins != 0 ) && ( pins != 4 ) && ( pins != 8 ) && ( pins != 16 ) ) )
	{
		return ( UCSI_UNSUPPORTED );
	}

	result = UCSI_Status( ucsi, connector, &status, &rdo );

	if ( result )
	{
		return ( result );
	}

	if ( ( status & 15 ) != 11 )
	{
		return ( UCSI_UNAVAILABLE );
	}

	result = UCSI_GetMode( ucsi, connector, 0, index );

	if ( result )
	{
		return ( result );
	}

	if ( ( ! ucsi->Length ) || ( UCSI_ReadLE( ucsi->Response, 2 ) != DP_SVID ) )
	{
		return ( UCSI_UNAVAILABLE );
	}

	if ( pins )
	{
		mode = UCSI_ReadLE( ucsi->Response + 2, 4 );

		if ( ( ! ( mode & 2 ) ) || ( ! ( PinMask( mode, 1 ) & pins ) ) )
		{
			return ( UCSI_UNAVAILABLE );
		}

		result = UCSI_Command( ucsi, 0x0d | ( connector << 16 ) );

		if ( result )
		{
			return ( result );
		}

		if ( ( index / 8 >= ucsi->Length ) || ( ! ( ucsi->Response[index / 8] & ( 1U << ( index % 8 ) ) ) ) )
		{
			return ( UCSI_UNAVAILABLE );
		}

		result = PartnerSupports( ucsi, connector, pins );

		if ( result )
		{
			return ( result );
		}
	}
	else
	{
		result = CurrentMode( ucsi, connector, index, &active );

		if ( ( result ) || ( ! active ) )
		{
			return ( result );
		}
	}

	result = UCSI_Command( ucsi, 0x0f | ( connector << 16 ) | ( ( pins != 0 ) << 23 ) |
		( index << 24 ) | ( (U64) pins << 32 ) );

	if ( result )
	{
		return ( result );
	}

	result = CurrentMode( ucsi, connector, index, &active );

	if ( result )
	{
		return ( result );
	}

	return ( active == ( pins != 0 ) ? UCSI_OK : UCSI_UNAVAILABLE );
}

// --
