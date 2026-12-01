
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

void
_fs_Object_Retire( struct FS_Struct *fs, struct FS_ObjNode *node )
{
	Remove( &node->on_Node );

	node->on_ObjectRemoved = TRUE;

	if ( ! node->on_References )
	{
		_fs_Node_Delete( fs, node );
	}
}

// --
