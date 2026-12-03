
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

// Caller holds cin_Gate.
S32
_fs_MTP_RefreshDue( struct FS_ObjNode *node, U32 now )
{
	struct CameraInfoNode *camera;

	U32 capabilities;

	camera = node->on_CameraRoot->on_Camera;
	capabilities = __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED );

	// Android may advertise change events without emitting them for metadata-only changes.
	return ( ( camera->cin_MTP ) && ( now - node->on_DirectoryChecked >= 3 ) &&
		( ( ! camera->cin_EventsReliable ) || ( ! camera->cin_ObjectEvents ) ||
		  ( capabilities & PTP_CAP_ANDROID ) || ( ! ( capabilities & PTP_CAP_OBJECT_CHANGE ) ) ) );
}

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
	U32 now;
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

	now = _fs_Storage_Time();

	ObtainSemaphore( &camera->cin_Gate );

	serial = camera->cin_RescanSerial;
	count = 0;

	for ( parent = node->on_Parent_dir; ( parent ) && ( parent->on_StorageRoot ); parent = parent->on_Parent_dir )
	{
		if ( ( parent->on_CheckedSerial < serial ) || ( _fs_MTP_RefreshDue( parent, now ) ) )
		{
			if ( count == PTP_MAX_DEPTH )
			{
				ReleaseSemaphore( &camera->cin_Gate );

				return ( ERROR_OBJECT_WRONG_TYPE );
			}

			parents[count++] = parent;
		}
	}

	ReleaseSemaphore( &camera->cin_Gate );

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
