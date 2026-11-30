
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

const U8 *
CDC_FindInterfaceFunctional( const struct CDCInterface *cdc, U8 number, U8 subtype, U8 minimum )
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
			selected = ( length >= 9 ) && ( desc[2] == number ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) && ( length >= minimum ) && ( desc[2] == subtype ) )
		{
			return ( desc );
		}
	}

	return ( NULL );
}

// --

const U8 *
CDC_FindFunctional( const struct CDCInterface *cdc, U8 subtype, U8 minimum )
{
	return ( CDC_FindInterfaceFunctional( cdc, cdc->Info.InterfaceNumber, subtype, minimum ) );
}

// --

void
CDC_LoadConfig( struct CDCInterface *cdc )
{
	const U8 *functional;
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

	if ( cdc->Info.SubClass == 0x01 )
	{
		functional = CDC_FindFunctional( cdc, 0x03, 4 );

		if ( functional )
		{
			cdc->DirectLineCapabilities = functional[3];
		}
	}
	else if ( cdc->Info.SubClass == 0x03 )
	{
		CDC_LoadTelephone( cdc );
	}
	else if ( cdc->Info.SubClass == 0x09 )
	{
		functional = CDC_FindFunctional( cdc, 0x14, 7 );

		if ( functional )
		{
			cdc->MaxCommand = functional[5] | ( (U16) functional[6] << 8 );
		}
	}
}

// --
