
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

// Keep removal identities when either bounded notice queue evicts them.
void
_usb_Forget_Notice( struct CameraInfoNode *camera, const struct PTPObjectNotice *notice )
{
	struct PTPObjectNotice *lost;
	U32 idx;

	if ( notice->Serial > camera->cin_RescanSerial )
	{
		camera->cin_RescanSerial = notice->Serial;
	}

	if ( ! notice->Removed )
	{
		return;
	}

	for ( idx = 0; idx < camera->cin_LostRemovalCount; idx++ )
	{
		lost = &camera->cin_LostRemovals[idx];

		if ( lost->Handle == notice->Handle )
		{
			if ( lost->Serial < notice->Serial )
			{
				lost->Serial = notice->Serial;
			}

			return;
		}
	}

	if ( camera->cin_LostRemovalCount == PTP_MAX_OBJECT_NOTICES )
	{
		lost = &camera->cin_LostRemovals[0];

		if ( lost->Serial > camera->cin_LostRemovalSerial )
		{
			camera->cin_LostRemovalSerial = lost->Serial;
		}

		camera->cin_LostRemovalCount--;

		memmove( camera->cin_LostRemovals, camera->cin_LostRemovals + 1,
			camera->cin_LostRemovalCount * sizeof( *notice ) );
	}

	camera->cin_LostRemovals[camera->cin_LostRemovalCount++] = *notice;
}

// --

static void
RetainNotice( struct CameraInfoNode *camera, const struct PTPObjectNotice *notice )
{
	if ( camera->cin_ObjectNoticeCount == PTP_MAX_OBJECT_NOTICES )
	{
		_usb_Forget_Notice( camera, &camera->cin_ObjectNotices[0] );

		camera->cin_ObjectNoticeCount--;

		memmove( camera->cin_ObjectNotices, camera->cin_ObjectNotices + 1,
			camera->cin_ObjectNoticeCount * sizeof( *notice ) );
	}

	camera->cin_ObjectNotices[camera->cin_ObjectNoticeCount++] = *notice;
}

// --

void
_usb_Resolve_Objects( struct USB_Struct *us )
{
	struct CameraInfoNode *camera;
	struct PTPObjectNotice notice;
	struct CommandMessage request;

	U32 budget;
	U32 generation;

	camera = &us->us_CameraNode;
	budget = camera->cin_PendingNoticeCount;

	while ( ( budget-- ) && ( camera->cin_PendingNoticeCount ) && ( ! us->us_Detached ) && ( ! us->us_TransportFailed ) )
	{
		ObtainSemaphore( &camera->cin_Gate );

		notice = camera->cin_PendingNotices[0];
		camera->cin_PendingNoticeCount--;
		generation = camera->cin_StorageGeneration;

		memmove( camera->cin_PendingNotices, camera->cin_PendingNotices + 1,
			camera->cin_PendingNoticeCount * sizeof( notice ) );

		if ( notice.Removed )
		{
			RetainNotice( camera, &notice );

			camera->cin_ResolvedSerial = notice.Serial;

			ReleaseSemaphore( &camera->cin_Gate );

			continue;
		}

		ReleaseSemaphore( &camera->cin_Gate );

		memset( &request, 0, sizeof( request ) );

		request.cm_Operation = PTP_Get_Object_Info;
		request.cm_ParameterCount = 1;
		request.cm_Parameters[0] = notice.Handle;
		request.cm_WantData = TRUE;
		request.cm_Allocate = TRUE;
		request.cm_Limit = PTP_METADATA_LIMIT;
		request.cm_Fenced = TRUE;
		request.cm_Generation = generation;

		_usb_Transaction( us, &request );

		ObtainSemaphore( &camera->cin_Gate );

		if ( ( ! us->us_Detached ) && ( notice.Serial > camera->cin_RescanSerial ) )
		{
			if ( ( generation == camera->cin_StorageGeneration ) &&
				( ! request.cm_Error ) && ( request.cm_Actual >= 53 ) )
			{
				memcpy( &notice.Storage, request.cm_Data, sizeof( notice.Storage ) );

				memcpy( &notice.Parent, request.cm_Data + 38, sizeof( notice.Parent ) );

				notice.Storage = LE_SWAP32( notice.Storage );
				notice.Parent = LE_SWAP32( notice.Parent );

				if ( notice.Parent == 0xffffffffU )
				{
					notice.Parent = 0;
				}

				RetainNotice( camera, &notice );
			}
			else if ( ( generation != camera->cin_StorageGeneration ) ||
				( request.cm_Response != PTP_Response_InvalidHandle ) )
			{
				camera->cin_RescanSerial = notice.Serial;
			}

			camera->cin_ResolvedSerial = notice.Serial;
		}

		ReleaseSemaphore( &camera->cin_Gate );

		FreeVec( request.cm_Data );
	}
}

// --
