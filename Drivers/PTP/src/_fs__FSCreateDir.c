
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

struct Lock *
_fs__FSCreateDir( struct FSVP *vp, LONG *res2, struct Lock *relative, const char *path )
{
	struct FS_Struct *fs;
	struct FS_ObjNode *parent;
	struct FS_ObjNode *node;
	struct FS_ObjLock *lock;
	struct CameraInfoNode *camera;

	const char *name;
	U32 capabilities;
	S32 error;

	fs = vp->FSV.FSPrivate;
	error = ERROR_DEVICE_NOT_MOUNTED;
	lock = NULL;

	ObtainSemaphore( &fs->fs_Semaphore );

	if ( ! fs->fs_Running )
	{
		goto done;
	}

	parent = _fs_New_Object_Parent( fs, &error, (PTR) relative, path, &name );

	if ( ! parent )
	{
		goto done;
	}

	if ( _fs_Node_Find( parent, (STR) name, strlen( name ) ) )
	{
		error = ERROR_OBJECT_EXISTS;
		goto done;
	}

	camera = parent->on_CameraRoot->on_Camera;
	capabilities = __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED );

	if ( ! ( capabilities & PTP_CAP_SEND_INFO ) )
	{
		error = ERROR_ACTION_NOT_KNOWN;
		goto done;
	}

	error = _fs_Storage_CheckAccess( parent, FALSE );

	if ( error )
	{
		goto done;
	}

	node = _fs_Node_CreateDir( fs, &error, (STR) name );

	if ( ! node )
	{
		goto done;
	}

	node->on_Parent_dir = parent;
	node->on_CameraRoot = parent->on_CameraRoot;
	node->on_StorageRoot = parent->on_StorageRoot;
	node->on_Storage = parent->on_Storage;
	node->on_Depth = parent->on_Depth + 1;

	error = _ptp_Send_Object_Info( node, PTP_Format_Association, 0, FALSE );

	if ( error )
	{
		_fs_Node_Delete( fs, node );
		goto done;
	}

	ObtainSemaphore( &camera->cin_Gate );

	_fs_Object_Track( camera, node );

	AddTail( &parent->on_Content_List, &node->on_Node );

	ReleaseSemaphore( &camera->cin_Gate );

	lock = _fs_Lock_New_From_Node( fs, node, &error, SHARED_LOCK );

done:

	ReleaseSemaphore( &fs->fs_Semaphore );

	if ( res2 )
	{
		*res2 = error;
	}

	return ( lock ? &lock->Lock : NULL );
}

// --
