
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

// An open lock on node pins the directory path under fs_Semaphore.
S32
_fs_Object_Refresh( struct FS_Struct *fs, struct FS_ObjNode *node )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode *parent;
	struct FS_ObjNode *parents[PTP_MAX_DEPTH];

	U64 serial;
	U32 count;
	S32 error;

	if ( ( ! node->on_StorageRoot ) || ( node->on_StorageRoot == node ) )
	{
		return ( 0 );
	}

	camera = node->on_CameraRoot->on_Camera;

	if ( ! camera )
	{
		return ( ERROR_DEVICE_NOT_MOUNTED );
	}

	ObtainSemaphore( &camera->cin_Gate );

	serial = camera->cin_RescanSerial;

	ReleaseSemaphore( &camera->cin_Gate );

	if ( ! serial )
	{
		return ( 0 );
	}

	count = 0;

	for ( parent = node->on_Parent_dir; parent && parent->on_StorageRoot; parent = parent->on_Parent_dir )
	{
		if ( parent->on_CheckedSerial < serial )
		{
			if ( count == PTP_MAX_DEPTH )
			{
				return ( ERROR_OBJECT_WRONG_TYPE );
			}

			parents[count++] = parent;
		}
	}

	while ( count )
	{
		parent = parents[--count];

		error = _fs_Node_Load( fs, parent );

		if ( error )
		{
			return ( error );
		}

		if ( ( parent->on_CheckedSerial < serial ) || ( ! _fs_Node_Online( node ) ) )
		{
			return ( ERROR_DEVICE_NOT_MOUNTED );
		}
	}

	return ( 0 );
}

// --
