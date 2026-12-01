
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S32
NoticeInvalidates( const struct PTPObjectNotice *notices, U32 count, const struct FS_ObjNode *node )
{
	U32 idx;

	for ( idx = 0; idx < count; idx++ )
	{
		if ( ( ( notices[idx].Kind == PTP_NOTICE_REMOVED ) ||
			 ( ( notices[idx].Kind == PTP_NOTICE_CHANGED ) && ( ! node->on_Pending ) ) ) &&
			( notices[idx].Handle == node->on_Handle ) &&
			( notices[idx].Serial > node->on_ObjectSerial ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

// The filesystem semaphore keeps the path alive for synchronous requests.
// The caller holds cin_Gate while checking notices and cached revisions.
S32
_fs_Object_Current( const struct CameraInfoNode *camera, const struct FS_ObjNode *node, S32 allow_rescan )
{
	for ( ; node && node->on_StorageRoot && node->on_StorageRoot != node; node = node->on_Parent_dir )
	{
		if ( ( node->on_ObjectRemoved ) || ( ( ! node->on_Pending ) && ( node->on_ChangeSerial > node->on_ObjectSerial ) ) )
		{
			return ( FALSE );
		}

		if ( node->on_Handle )
		{
			if ( ( ( ! allow_rescan ) && ( node->on_Parent_dir->on_CheckedSerial < camera->cin_RescanSerial ) ) ||
				( NoticeInvalidates( camera->cin_ObjectNotices, camera->cin_ObjectNoticeCount, node ) ) ||
				( NoticeInvalidates( camera->cin_PendingNotices, camera->cin_PendingNoticeCount, node ) ) ||
				( NoticeInvalidates( &camera->cin_ResolvingNotice, 1, node ) ) ||
				( NoticeInvalidates( camera->cin_LostRemovals, camera->cin_LostRemovalCount, node ) ) )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

S32
_fs_Node_Online( struct FS_ObjNode *node )
{
	struct CameraInfoNode *camera;

	S32 valid;

	if ( ! node->on_CameraRoot )
	{
		return ( TRUE );
	}

	camera = node->on_CameraRoot->on_Camera;

	if ( ( ! camera ) || ( ( node->on_StorageRoot ) && ( node->on_StorageRoot->on_StorageRemoved ) ) )
	{
		return ( FALSE );
	}

	ObtainSemaphore( &camera->cin_Gate );

	valid = camera->cin_Online;

	if ( ( valid ) && ( node->on_StorageRoot ) )
	{
		valid = ( ! camera->cin_InvalidateStores ) && ( _fs_Object_Current( camera, node, TRUE ) ) &&
			( ! _fs_Store_Removed( node->on_Storage, camera->cin_Removals, camera->cin_RemovalCount ) );
	}

	ReleaseSemaphore( &camera->cin_Gate );

	return ( valid );
}

// --
