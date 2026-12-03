
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

// Takes ownership of base and returns the allocated directory name.
STR
_fs_Unique_Name( struct FS_ObjNode *parent, STR base, const struct FS_ObjNode *ignore )
{
	struct FS_ObjNode *found;

	STR name;
	U32 suffix;

	if ( ! base )
	{
		return ( NULL );
	}

	found = _fs_Node_Find( parent, base, strlen( base ) );

	if ( ( ! found ) || ( found == ignore ) )
	{
		return ( base );
	}

	for( suffix = 2; ; suffix++ )
	{
		name = ASPrintf( "%s-%lu", base, suffix );

		found = name ? _fs_Node_Find( parent, name, strlen( name ) ) : NULL;

		if ( ( ! found ) || ( found == ignore ) )
		{
			break;
		}

		FreeVec( name );
	}

	FreeVec( base );

	return ( name );
}

// --
