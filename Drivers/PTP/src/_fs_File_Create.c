
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

struct FS_ObjLock *
_fs_File_Create( struct FS_Struct *fs, S32 *res2, struct FS_ObjLock *rel, STR path )
{
	struct FS_ObjNode *parent;
	struct FS_ObjNode *node;
	struct FS_ObjLock *lock;
	struct CameraInfoNode *camera;

	const char *name;

	parent = _fs_New_Object_Parent( fs, res2, rel, path, &name );

	if ( ! parent )
	{
		return ( NULL );
	}

	camera = parent->on_CameraRoot ? parent->on_CameraRoot->on_Camera : NULL;

	if ( ( ! parent->on_Storage ) || ( ! camera ) || ( ! __atomic_load_n( &camera->cin_CanUpload, __ATOMIC_RELAXED ) ) )
	{
		*res2 = ERROR_DISK_WRITE_PROTECTED;

		return ( NULL );
	}

	node = _fs_Node_Find( parent, (STR) name, strlen( name ) );

	if ( node )
	{
		if ( node->on_Pending )
		{
			*res2 = ERROR_OBJECT_IN_USE;
		}
		else
		{
			*res2 = node->on_Type == FSO_TYPE_DIRECTORY ? ERROR_OBJECT_WRONG_TYPE : ERROR_WRITE_PROTECTED;
		}

		return ( NULL );
	}

	*res2 = _fs_Storage_CheckWrite( parent );

	if ( *res2 )
	{
		return ( NULL );
	}

	node = _fs_Node_CreateDir( fs, res2, (STR) name );

	if ( ! node )
	{
		return ( NULL );
	}

	node->on_Parent_dir = parent;
	node->on_CameraRoot = parent->on_CameraRoot;
	node->on_StorageRoot = parent->on_StorageRoot;
	node->on_Storage = parent->on_Storage;
	node->on_Depth = parent->on_Depth + 1;
	node->on_Type = FSO_TYPE_FILE;

	lock = _fs_Lock_New_From_Node( fs, node, res2, EXCLUSIVE_LOCK );

	if ( ! lock )
	{
		_fs_Node_Delete( fs, node );

		return ( NULL );
	}

	node->on_Pending = TRUE;

	AddTail( & parent->on_Content_List, & node->on_Node );

	*res2 = _fs_FileCache_Create( lock, MODE_READWRITE );

	if ( *res2 )
	{
		_fs_Lock_Free( fs, lock );

		return ( NULL );
	}

	return ( lock );
}

// --
