
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"

// --

static BOOL
DFU_Descriptor( struct DFUTarget *target, const U8 *config, U32 size, U8 protocol )
{
	const U8 *functional;

	U32 length;
	BOOL active;
	BOOL selected;
	BOOL present;

	functional = NULL;
	active = FALSE;
	selected = FALSE;
	present = FALSE;

	while( size >= 2 )
	{
		length = config[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			return ( FALSE );
		}

		if ( config[1] == DSCTYPE_Interface )
		{
			active = ( ( length >= sizeof( struct USB2_Interface_Desc ) ) &&
				( config[2] == target->Interface.IFC_Num ) &&
				( config[5] == USBCLASS_Application_Specific ) && ( config[6] == DFU_SUBCLASS ) &&
				( config[7] == protocol ) && ( ! config[4] ) );
			selected = ( active ) && ( config[3] == target->Alternate );
			present |= selected;
		}
		else if ( ( active ) && ( config[1] == 0x21 ) && ( length >= 9 ) )
		{
			if ( ( config[8] != 1 ) || ( ( config[7] != 0 ) && ( config[7] != 0x10 ) ) )
			{
				if ( selected )
				{
					return ( FALSE );
				}
			}
			else if ( selected )
			{
				functional = config;
				break;
			}
			// A single functional descriptor can apply to all DFU alternates.
			else if ( ( ! functional ) && ( protocol == DFU_MODE ) )
			{
				functional = config;
			}
		}

		config += length;
		size -= length;
	}

	if ( ( ! present ) || ( ! functional ) )
	{
		return ( FALSE );
	}

	target->Attributes = functional[2];
	target->DetachTimeout = (U16) functional[3] | ( (U16) functional[4] << 8 );
	target->TransferSize = (U16) functional[5] | ( (U16) functional[6] << 8 );

	return ( ( protocol == DFU_RUNTIME ) || ( target->TransferSize ) );
}

// --

static BOOL
DFU_Target( struct DFUTarget *target, U8 protocol )
{
	U8 *config;
	U32 size;
	BOOL found;

	if ( ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_ConfigSize, & size, sizeof( size ) ) != sizeof( size ) ) ||
		( size < sizeof( struct USB2_Config_Desc ) ) || ( size > 65535 ) )
	{
		return ( FALSE );
	}

	config = AllocVecTags( size, TAG_END );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = ( ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_ConfigDesc, config, size ) == size ) &&
		( DFU_Descriptor( target, config, size, protocol ) ) &&
		( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_DeviceDesc, & target->Device,
			sizeof( target->Device ) ) == sizeof( target->Device ) ) );

	FreeVec( config );

	return ( found );
}

// --

BOOL
DFU_Find( U32 index, U8 alternate, U8 protocol, struct DFUTarget *target )
{
	U32 candidate;

	target->Alternate = alternate;

	for( candidate = 0; ; candidate++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_Application_Specific, USB2Tag_Find_SubClass, DFU_SUBCLASS,
			USB2Tag_Find_Index, candidate, USB2Tag_Find_SeeClaimed, TRUE,
			USB2Tag_Find_Copy, & target->Interface, TAG_END ) != & target->Interface )
		{
			return ( FALSE );
		}

		if ( DFU_Target( target, protocol ) )
		{
			if ( ! index )
			{
				return ( TRUE );
			}

			index--;
		}
	}
}

// --
