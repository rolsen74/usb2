
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

S32
CDC_ISDNRequest( const struct CDCInterface *cdc, const struct CDCRequest *request )
{
	U8 subtype;

	subtype = cdc->ISDN.Entities[request->Command.Value & 0xff];

	if ( ( subtype != CDC_ISDN_PROTOCOL_UNIT ) && ( subtype != CDC_ISDN_EXTENSION_UNIT ) )
	{
		return ( FALSE );
	}

	switch ( request->Command.Request )
	{
		case CDC_ISDN_SET_UNIT:		return ( ( cdc->ISDN.Capabilities & CDC_ISDN_SET ) != 0 );
		case CDC_ISDN_GET_UNIT:		return ( TRUE );
		case CDC_ISDN_CLEAR_UNIT:	return ( ( cdc->ISDN.Capabilities & CDC_ISDN_CLEAR ) != 0 );
		default:					return ( FALSE );
	}
}

// --
