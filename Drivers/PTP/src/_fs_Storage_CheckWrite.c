
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

S32
_fs_Storage_CheckAccess( struct FS_ObjNode *node, S32 deleting )
{
	struct FS_ObjNode *store;
	struct CameraInfoNode *camera;

	S32 error;
	U32 now;

	store = node->on_StorageRoot;
	camera = node->on_CameraRoot ? node->on_CameraRoot->on_Camera : NULL;

	if ( ( ! store ) || ( ! camera ) )
	{
		return ( ERROR_DISK_WRITE_PROTECTED );
	}

	if ( ! _fs_Node_Online( node ) )
	{
		return ( ERROR_DEVICE_NOT_MOUNTED );
	}

	now = _fs_Storage_Time();

	error = _fs_Storage_RefreshInfo( store, now, node );

	if ( ! _fs_Node_Online( node ) )
	{
		return ( ERROR_DEVICE_NOT_MOUNTED );
	}

	if ( error )
	{
		return ( error );
	}

	// Reserved access values retain the upload path's conservative handling.
	if ( ( store->on_StorageSpace.Access != PTP_STORAGE_ACCESS_READ_WRITE ) &&
		( ( ! deleting ) || ( store->on_StorageSpace.Access != PTP_STORAGE_ACCESS_READ_ONLY_DELETE ) ) )
	{
		return ( ERROR_DISK_WRITE_PROTECTED );
	}

	return ( 0 );
}

// --

S32
_fs_Storage_CheckWrite( struct FS_ObjNode *node )
{
	struct CameraInfoNode *camera;

	camera = node->on_CameraRoot ? node->on_CameraRoot->on_Camera : NULL;

	if ( ( ! camera ) || ( ! __atomic_load_n( &camera->cin_CanUpload, __ATOMIC_RELAXED ) ) )
	{
		return ( ERROR_DISK_WRITE_PROTECTED );
	}

	return ( _fs_Storage_CheckAccess( node, FALSE ) );
}

// --
