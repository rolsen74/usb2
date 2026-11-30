
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

static U16
FindMaxCommand( const struct CDCInterface *cdc, U8 subtype )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	S32 selected;

	selected = FALSE;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) && ( length == 7 ) && ( desc[2] == subtype ) )
		{
			return ( desc[5] | ( (U16) desc[6] << 8 ) );
		}
	}

	return ( 0 );
}

// --

void
CDC_LoadConfig( struct CDCInterface *cdc )
{
	U8 *config;
	U32 length;

	if ( ( cdc->USB->USB2_Attr_Get( cdc->Info.FunctionID, USB2Tag_Attr_ConfigSize, &length, sizeof( length ) ) != sizeof( length ) ) ||
		( length < 9 ) || ( length > USB2_CDC_MAX_TRANSFER ) )
	{
		return;
	}

	config = IExec->AllocVecTags( length, TAG_END );

	if ( ! config )
	{
		return;
	}

	if ( cdc->USB->USB2_Attr_Get( cdc->Info.FunctionID, USB2Tag_Attr_ConfigDesc, config, length ) != length )
	{
		IExec->FreeVec( config );

		return;
	}

	cdc->Config = config;
	cdc->ConfigSize = length;

	if ( cdc->Info.SubClass == 0x03 )
	{
		cdc->MaxCommand = FindMaxCommand( cdc, 0x18 );
	}
}

// --
