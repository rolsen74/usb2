
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

STR
_fs_Storage_Name( struct FS_ObjNode *parent, U32 id, struct FS_StorageSpace *space )
{
	STR base;
	char description[127];
	char label[127];

	_fs_Storage_Info( parent->on_Camera, NULL, id, space, description, label );

	if ( label[0] )
	{
		base = ASPrintf( "%s", label );
	}
	else if ( description[0] )
	{
		base = ASPrintf( "%s", description );
	}
	else
	{
		base = ASPrintf( "Storage-%08lx", id );
	}

	return ( _fs_Unique_Name( parent, base, NULL ) );
}

// --
