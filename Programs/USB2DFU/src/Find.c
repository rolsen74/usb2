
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
	U32 length;
	BOOL active;

	active = FALSE;

	while( size >= 2 )
	{
		length = config[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			break;
		}

		if ( config[1] == DSCTYPE_Interface )
		{
			active = ( ( length >= sizeof( struct USB2_Interface_Desc ) ) &&
				( config[2] == target->Interface.IFC_Num ) && ( config[3] == target->Alternate ) &&
				( config[5] == USBCLASS_Application_Specific ) && ( config[6] == DFU_SUBCLASS ) &&
				( config[7] == protocol ) );
		}
		else if ( ( active ) && ( config[1] == 0x21 ) && ( length >= 9 ) )
		{
			if ( ( config[8] != 1 ) || ( ( config[7] != 0 ) && ( config[7] != 0x10 ) ) )
			{
				return ( FALSE );
			}

			target->Attributes = config[2];
			target->DetachTimeout = (U16) config[3] | ( (U16) config[4] << 8 );
			target->TransferSize = (U16) config[5] | ( (U16) config[6] << 8 );

			return ( ( protocol == DFU_RUNTIME ) || ( target->TransferSize ) );
		}

		config += length;
		size -= length;
	}

	return ( FALSE );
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
