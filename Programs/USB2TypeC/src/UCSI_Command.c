
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TypeC.h"

// --

#define CCI_RESET ( UINT32_C(1) << 27 )
#define CCI_BUSY ( UINT32_C(1) << 28 )
#define CCI_ACK ( UINT32_C(1) << 29 )
#define CCI_ERROR ( UINT32_C(1) << 30 )
#define CCI_COMPLETE ( UINT32_C(1) << 31 )
#define CCI_UNSUPPORTED ( UINT32_C(1) << 25 )

// --

U32
UCSI_ReadLE( const U8 *bytes, U32 length )
{
	U32 value;

	value = 0;

	while( length )
	{
		value = ( value << 8 ) | bytes[--length];
	}

	return ( value );
}

// --

static S32
Exchange( struct UCSI *ucsi, U64 command, U32 expect, U32 *cci )
{
	U8 control[8];
	U8 reply[4];
	U8 interrupt;
	U32 index;
	U32 attempt;
	U32 length;

	for( index = 0; index < sizeof( control ); index++ )
	{
		control[index] = command >> ( index * 8 );
	}

	if ( ! ucsi->Write( ucsi->Context, 0xf008, control, sizeof( control ) ) )
	{
		return ( UCSI_IO );
	}

	for( attempt = 0; attempt < 250; attempt++ )
	{
		ucsi->Delay( ucsi->Context );

		if ( ! ucsi->Read( ucsi->Context, CCG_INTERRUPT, &interrupt, 1 ) )
		{
			return ( UCSI_IO );
		}

		if ( ( expect == CCI_RESET ) || ( interrupt & CCG_UCSI_EVENT ) )
		{
			if ( ! ucsi->Read( ucsi->Context, 0xf004, reply, sizeof( reply ) ) )
			{
				return ( UCSI_IO );
			}

			*cci = UCSI_ReadLE( reply, sizeof( reply ) );
			length = ( *cci >> 8 ) & 0xff;

			// Capture MESSAGE_IN before releasing CCG's interrupt latch.
			if ( ( expect == CCI_COMPLETE ) && ( *cci & expect ) && ( length ) &&
				( length <= sizeof( ucsi->Response ) ) &&
				( ! ucsi->Read( ucsi->Context, 0xf010, ucsi->Response, length ) ) )
			{
				return ( UCSI_IO );
			}

			interrupt &= CCG_UCSI_EVENT;

			if ( ( interrupt ) && ( ! ucsi->Write( ucsi->Context, CCG_INTERRUPT, &interrupt, 1 ) ) )
			{
				return ( UCSI_IO );
			}

			if ( ( *cci & expect ) && ( ! ( *cci & CCI_BUSY ) ) )
			{
				return ( UCSI_OK );
			}
		}
	}

	return ( UCSI_TIMEOUT );
}

// --

S32
UCSI_Command( struct UCSI *ucsi, U64 command )
{
	U32 cci;
	U32 ack;
	U32 length;
	S32 result;

	ucsi->Length = 0;

	result = Exchange( ucsi, command, CCI_COMPLETE, &cci );

	if ( result )
	{
		return ( result );
	}

	length = ( cci >> 8 ) & 0xff;

	result = Exchange( ucsi, 0x00020004, CCI_ACK, &ack );

	if ( result )
	{
		return ( result );
	}

	if ( ( cci | ack ) & CCI_UNSUPPORTED )
	{
		return ( UCSI_UNSUPPORTED );
	}

	if ( ( cci | ack ) & CCI_ERROR )
	{
		return ( UCSI_REJECTED );
	}

	if ( length > sizeof( ucsi->Response ) )
	{
		return ( UCSI_PROTOCOL );
	}

	ucsi->Length = length;

	return ( UCSI_OK );
}

// --

S32
UCSI_Start( struct UCSI *ucsi, S32 initialize )
{
	U8 version[2];
	U32 cci;
	U32 revision;
	S32 result;

	if ( ! ucsi->Read( ucsi->Context, 0xf000, version, sizeof( version ) ) )
	{
		return ( UCSI_IO );
	}

	revision = UCSI_ReadLE( version, sizeof( version ) );

	if ( ( revision < 0x0100 ) || ( revision > 0x0120 ) )
	{
		return ( UCSI_UNSUPPORTED );
	}

	if ( initialize )
	{
		result = Exchange( ucsi, 1, CCI_RESET, &cci );

		if ( result )
		{
			return ( result );
		}

		result = UCSI_Command( ucsi, 0x00010005 );

		if ( result )
		{
			return ( result );
		}
	}

	result = UCSI_Command( ucsi, 6 );

	if ( result )
	{
		return ( result );
	}

	if ( ( ucsi->Length != 16 ) || ( ! ( ucsi->Response[4] & 0x7f ) ) )
	{
		return ( UCSI_PROTOCOL );
	}

	ucsi->Connectors = ucsi->Response[4] & 0x7f;
	ucsi->Features = ucsi->Response[5];
	ucsi->AltModes = ucsi->Response[8];

	return ( UCSI_OK );
}

// --
