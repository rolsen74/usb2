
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
_fs__FSDelete( struct FSVP *vp, LONG *res2, struct Lock *relative, const char *path )
{
	struct FS_Struct *fs;
	struct FS_ObjNode *node;
	struct CameraInfoNode *camera;
	struct CommandMessage request;

	S32 error;

	fs = vp->FSV.FSPrivate;
	error = ERROR_DEVICE_NOT_MOUNTED;

	ObtainSemaphore( &fs->fs_Semaphore );

	if ( ! fs->fs_Running )
	{
		goto done;
	}

	node = _fs_Node_Locate_Rel( fs, &error, (PTR) relative, (STR) path );

	if ( ! node )
	{
		goto done;
	}

	// DeleteObject on an association can recursively delete its contents.
	if ( ( ! node->on_Handle ) || ( node->on_Type != FSO_TYPE_FILE ) )
	{
		error = ERROR_DELETE_PROTECTED;
		goto done;
	}

	if ( node->on_References )
	{
		error = ERROR_OBJECT_IN_USE;
		goto done;
	}

	camera = node->on_CameraRoot->on_Camera;

	if ( ! ( __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED ) & PTP_CAP_DELETE ) )
	{
		error = ERROR_ACTION_NOT_KNOWN;
		goto done;
	}

	error = _fs_Storage_CheckAccess( node, TRUE );

	if ( error )
	{
		goto done;
	}

	memset( &request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Delete_Object;
	request.cm_ParameterCount = 1;
	request.cm_Parameters[0] = node->on_Handle;

	error = _fs_Camera_Request_Node( node, &request );

	if ( request.cm_Response == PTP_Response_OK )
	{
		// The camera may send ObjectRemoved before its response.
		_fs_Object_Retire( fs, node );

		error = 0;
	}

done:

	ReleaseSemaphore( &fs->fs_Semaphore );

	if ( res2 )
	{
		*res2 = error;
	}

	return ( error ? DOSFALSE : DOSTRUE );
}

// --
