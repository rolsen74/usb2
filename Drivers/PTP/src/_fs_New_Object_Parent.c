
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

struct FS_ObjNode *
_fs_New_Object_Parent( struct FS_Struct *fs, S32 *error, struct FS_ObjLock *relative, const char *path, const char **name )
{
	struct FS_ObjNode *parent;

	const char *split;
	const char *check;
	STR prefix;
	U32 length;

	if ( ( ! path ) || ( ! *path ) )
	{
		*error = ERROR_INVALID_COMPONENT_NAME;

		return ( NULL );
	}

	split = strrchr( path, '/' );

	if ( ( ! split ) && ( ! Strnicmp( path, "PTP:", 4 ) ) )
	{
		split = path + 3;
	}

	*name = split ? split + 1 : path;
	length = strlen( *name );

	if ( ( ! length ) || ( length > 254 ) || ( ( length == 1 ) && ( **name == '*' ) ) )
	{
		*error = ERROR_INVALID_COMPONENT_NAME;

		return ( NULL );
	}

	for ( check = *name; *check; check++ )
	{
		if ( ( (U8) *check < 32 ) || ( (U8) *check == 255 ) || ( *check == ':' ) )
		{
			*error = ERROR_INVALID_COMPONENT_NAME;

			return ( NULL );
		}
	}

	if ( split )
	{
		length = split + 1 - path;

		prefix = AllocVecTags( length + 1, TAG_END );

		if ( ! prefix )
		{
			*error = ERROR_NO_FREE_STORE;

			return ( NULL );
		}

		memcpy( prefix, path, length );

		prefix[length] = 0;

		parent = _fs_Node_Locate_Rel( fs, error, relative, prefix );

		FreeVec( prefix );
	}
	else
	{
		parent = _fs_Node_Locate_Rel( fs, error, relative, "" );
	}

	if ( parent )
	{
		if ( ( parent->on_Type != FSO_TYPE_DIRECTORY ) || ( ! parent->on_StorageRoot ) )
		{
			*error = ERROR_OBJECT_WRONG_TYPE;

			return ( NULL );
		}

		*error = _fs_Node_Load( fs, parent );

		if ( *error )
		{
			return ( NULL );
		}
	}

	return ( parent );
}

// --
