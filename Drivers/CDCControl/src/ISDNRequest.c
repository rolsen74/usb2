
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include "../../../inc_Private/usb2_cdc_isdn.h"

// --

S32
CDC_ISDNRequest( const struct CDCInterface *cdc, const struct CDCRequest *request )
{
	struct CDCISDNTopology topology;

	U8 subtype;

	if ( ! CDC_ISDNTopology( cdc->Config, cdc->ConfigSize, cdc->Info.InterfaceNumber, &topology ) )
	{
		return ( FALSE );
	}

	subtype = topology.Entities[request->Command.Value & 0xff];

	if ( ( subtype != CDC_ISDN_PROTOCOL_UNIT ) && ( subtype != CDC_ISDN_EXTENSION_UNIT ) )
	{
		return ( FALSE );
	}

	switch ( request->Command.Request )
	{
		case CDC_ISDN_SET_UNIT:		return ( ( topology.Capabilities & CDC_ISDN_SET ) != 0 );
		case CDC_ISDN_GET_UNIT:		return ( TRUE );
		case CDC_ISDN_CLEAR_UNIT:	return ( ( topology.Capabilities & CDC_ISDN_CLEAR ) != 0 );
		default:					return ( FALSE );
	}
}

// --
