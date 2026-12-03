
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef USB2_SMARTCARD_ATR_H
#define USB2_SMARTCARD_ATR_H

// --

static inline S32
USB2_SmartCardValidATR( const U8 *atr, U32 size )
{
	U32 idx;
	U32 historical;
	U8 interfaces;
	U8 checksum;
	U8 protocol;
	U8 next;
	S32 first;

	if ( ( size < 2 ) || ( ( atr[0] != 0x3b ) && ( atr[0] != 0x3f ) ) )
	{
		return ( FALSE );
	}

	idx = 2;
	historical = atr[1] & 15;
	interfaces = atr[1] >> 4;
	protocol = 0;
	first = TRUE;

	while( interfaces )
	{
		idx += ( interfaces & 1 ) + ( ( interfaces >> 1 ) & 1 ) + ( ( interfaces >> 2 ) & 1 );

		if ( idx > size )
		{
			return ( FALSE );
		}

		if ( ! ( interfaces & 8 ) )
		{
			break;
		}

		if ( idx == size )
		{
			return ( FALSE );
		}

		interfaces = atr[idx] >> 4;
		next = atr[idx] & 15;
		idx++;

		if ( ( next < protocol ) || ( ( first ) && ( next == 15 ) ) )
		{
			return ( FALSE );
		}

		first = FALSE;
		protocol = next;
	}

	if ( size - idx != historical + ( protocol != 0 ) )
	{
		return ( FALSE );
	}

	if ( protocol )
	{
		checksum = 0;

		for ( idx = 1; idx < size; idx++ )
		{
			checksum ^= atr[idx];
		}

		return ( ! checksum );
	}

	return ( TRUE );
}

#endif
