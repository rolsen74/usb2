
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

static BOOL
TMC_Protocol( struct USB2_Interface *ifc, U8 *protocol )
{
	U8 *config;
	U32 remaining;
	U32 offset;
	U32 length;
	BOOL found;

	if ( ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigSize, & remaining, sizeof( remaining ) ) != sizeof( remaining ) ) ||
		( remaining < sizeof( struct USB2_Config_Desc ) ) || ( remaining > 65535 ) )
	{
		return ( FALSE );
	}

	config = AllocVecTags( remaining, TAG_END );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = FALSE;
	offset = 0;

	if ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigDesc, config, remaining ) == remaining )
	{
		while( remaining >= 2 )
		{
			length = config[offset];

			if ( ( length < 2 ) || ( length > remaining ) )
			{
				break;
			}

			if ( ( length >= sizeof( struct USB2_Interface_Desc ) ) && ( config[offset + 1] == DSCTYPE_Interface ) &&
				( config[offset + 2] == ifc->IFC_Num ) && ( config[offset + 3] == 0 ) &&
				( config[offset + 5] == USBCLASS_Application_Specific ) && ( config[offset + 6] == TMC_SUBCLASS ) )
			{
				*protocol = config[offset + 7];
				found = ( *protocol <= 1 );
				break;
			}

			offset += length;
			remaining -= length;
		}
	}

	FreeVec( config );

	return ( found );
}

// --

BOOL
TMC_Find( U32 index, struct USB2_Interface *ifc, U8 *protocol )
{
	U32 candidate;

	for( candidate = 0; ; candidate++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_Application_Specific,
			USB2Tag_Find_SubClass, TMC_SUBCLASS, USB2Tag_Find_SeeClaimed, TRUE,
			USB2Tag_Find_Index, candidate, USB2Tag_Find_Copy, ifc, TAG_END ) != ifc )
		{
			return ( FALSE );
		}

		if ( TMC_Protocol( ifc, protocol ) )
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
