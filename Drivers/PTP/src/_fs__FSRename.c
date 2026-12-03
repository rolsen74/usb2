
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

LONG
_fs__FSRename( struct FSVP *vp, LONG *res2, struct Lock *from, const char *source, struct Lock *to, const char *destination )
{
	struct FS_Struct *fs;
	struct FS_ObjNode *node;
	struct FS_ObjNode *parent;
	struct FS_ObjNode *ancestor;
	struct FS_ObjNode *existing;
	struct FS_ObjLock *target_lock;
	struct CameraInfoNode *camera;
	struct CommandMessage request;

	const char *name;
	U8 property[1 + 2 * 255];
	U32 length;
	U32 index;
	U32 capabilities;
	S32 error;

	fs = vp->FSV.FSPrivate;
	error = ERROR_DEVICE_NOT_MOUNTED;
	target_lock = NULL;

	ObtainSemaphore( &fs->fs_Semaphore );

	if ( ! fs->fs_Running )
	{
		goto done;
	}

	// Source lookup may refresh or retire the destination's cached ancestors.
	parent = _fs_New_Object_Parent( fs, &error, (PTR) to, destination, &name );

	if ( ! parent )
	{
		goto done;
	}

	target_lock = _fs_Lock_New_From_Node( fs, parent, &error, SHARED_LOCK );

	if ( ! target_lock )
	{
		goto done;
	}

	node = _fs_Node_Locate_Rel( fs, &error, (PTR) from, (STR) source );

	if ( ! node )
	{
		goto done;
	}

	if ( ! _fs_Node_Online( parent ) )
	{
		error = ERROR_DEVICE_NOT_MOUNTED;
		goto done;
	}

	if ( ( ! node->on_Handle ) || ( parent->on_StorageRoot != node->on_StorageRoot ) )
	{
		error = ERROR_RENAME_ACROSS_DEVICES;
		goto done;
	}

	if ( node->on_References )
	{
		error = ERROR_OBJECT_IN_USE;
		goto done;
	}

	length = strlen( name );

	existing = _fs_Node_Find( parent, (STR) name, length );

	if ( ( existing ) && ( existing != node ) )
	{
		error = ERROR_OBJECT_EXISTS;
		goto done;
	}

	error = _fs_Storage_CheckAccess( node, FALSE );

	if ( error )
	{
		goto done;
	}

	camera = node->on_CameraRoot->on_Camera;
	capabilities = __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED );

	memset( &request, 0, sizeof( request ) );

	request.cm_Parameters[0] = node->on_Handle;

	if ( parent == node->on_Parent_dir )
	{
		if ( ! strcmp( name, node->on_Name ) )
		{
			goto done;
		}

		error = _ptp_Object_Property_Writable( node, PTP_MTP_ObjectFileName );

		if ( error )
		{
			goto done;
		}

		memset( property, 0, sizeof( property ) );

		property[0] = length + 1;

		for ( index = 0; index < length; index++ )
		{
			property[1 + 2 * index] = name[index];
		}

		request.cm_Operation = PTP_MTP_SetObjectPropValue;
		request.cm_ParameterCount = 2;
		request.cm_Parameters[1] = PTP_MTP_ObjectFileName;
		request.cm_Data = property;
		request.cm_Limit = 1 + 2 * ( length + 1 );
		request.cm_SendData = TRUE;
	}
	else
	{
		if ( ( ! ( capabilities & PTP_CAP_MOVE ) ) || ( strcmp( name, node->on_Name ) ) )
		{
			error = ERROR_ACTION_NOT_KNOWN;
			goto done;
		}

		for ( ancestor = parent; ancestor; ancestor = ancestor->on_Parent_dir )
		{
			if ( ancestor == node )
			{
				error = ERROR_OBJECT_WRONG_TYPE;
				goto done;
			}
		}

		request.cm_Operation = PTP_Move_Object;
		request.cm_ParameterCount = 3;
		request.cm_Parameters[1] = parent->on_Storage;
		request.cm_Parameters[2] = parent->on_Handle;
	}

	error = _fs_Camera_Request_Node( node, &request );

	if ( request.cm_Response == PTP_Response_OK )
	{
		node->on_Parent_dir->on_ReconcilePending = TRUE;
		parent->on_ReconcilePending = TRUE;

		_fs_Object_Retire( fs, node );

		error = 0;
	}

done:

	if ( target_lock )
	{
		_fs_Lock_Free( fs, target_lock );
	}

	ReleaseSemaphore( &fs->fs_Semaphore );

	if ( res2 )
	{
		*res2 = error;
	}

	return ( error ? DOSFALSE : DOSTRUE );
}

// --
