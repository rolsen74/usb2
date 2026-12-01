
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

	if ( notice->Kind != PTP_NOTICE_REMOVED )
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

static S32
NewerNotice( const struct CameraInfoNode *camera, const struct PTPObjectNotice *notice )
{
	U32 idx;

	for ( idx = 0 ; idx < camera->cin_PendingNoticeCount ; idx++ )
	{
		if ( ( camera->cin_PendingNotices[idx].Handle == notice->Handle ) &&
			( camera->cin_PendingNotices[idx].Serial > notice->Serial ) &&
			( ( notice->Kind != PTP_NOTICE_CHANGED ) || ( camera->cin_PendingNotices[idx].Kind == PTP_NOTICE_CHANGED ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

void
_usb_Resolve_Objects( struct USB_Struct *us )
{
	struct CameraInfoNode *camera;
	struct PTPObjectNotice notice;
	struct CommandMessage request;

	U64 skipped_change;
	U32 budget;
	U32 generation;
	S32 valid;

	camera = &us->us_CameraNode;
	budget = PTP_MAX_OBJECT_NOTICES;
	skipped_change = 0;

	while ( ( budget-- ) && ( camera->cin_PendingNoticeCount ) && ( ! us->us_Detached ) && ( ! us->us_TransportFailed ) )
	{
		ObtainSemaphore( &camera->cin_Gate );

		notice = camera->cin_PendingNotices[0];
		camera->cin_PendingNoticeCount--;
		generation = camera->cin_StorageGeneration;

		memmove( camera->cin_PendingNotices, camera->cin_PendingNotices + 1,
			camera->cin_PendingNoticeCount * sizeof( notice ) );

		if ( notice.Kind == PTP_NOTICE_REMOVED )
		{
			RetainNotice( camera, &notice );

			camera->cin_ResolvedSerial = notice.Serial;

			ReleaseSemaphore( &camera->cin_Gate );

			continue;
		}

		camera->cin_ResolvingNotice = notice;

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

		camera->cin_ResolvingNotice.Serial = 0;

		if ( ( ! us->us_Detached ) && ( notice.Serial > camera->cin_RescanSerial ) &&
			( NewerNotice( camera, &notice ) ) )
		{
			if ( notice.Kind == PTP_NOTICE_CHANGED )
			{
				skipped_change = notice.Serial;
			}
		}
		else if ( ( ! us->us_Detached ) && ( notice.Serial > camera->cin_RescanSerial ) )
		{
			valid = ( generation == camera->cin_StorageGeneration ) &&
				( ! request.cm_Error ) && ( request.cm_Data ) && ( request.cm_Actual >= 53 );

			if ( valid )
			{
				notice.Format = request.cm_Data[4] | ( (U16) request.cm_Data[5] << 8 );

				memcpy( &notice.Storage, request.cm_Data, sizeof( notice.Storage ) );

				memcpy( &notice.Parent, request.cm_Data + 38, sizeof( notice.Parent ) );

				notice.Storage = LE_SWAP32( notice.Storage );
				notice.Parent = LE_SWAP32( notice.Parent );

				if ( notice.Parent == 0xffffffffU )
				{
					notice.Parent = 0;
				}

				if ( notice.Kind == PTP_NOTICE_CHANGED )
				{
					valid = ( notice.Storage ) && ( notice.Storage != 0xffffffffU ) && ( notice.Parent != notice.Handle );
				}
			}

			if ( valid )
			{
				RetainNotice( camera, &notice );
			}
			else if ( ( notice.Kind == PTP_NOTICE_CHANGED ) || ( generation != camera->cin_StorageGeneration ) ||
				( request.cm_Response != PTP_Response_InvalidHandle ) )
			{
				camera->cin_RescanSerial = notice.Serial;
			}
		}

		if ( notice.Serial > camera->cin_ResolvedSerial )
		{
			camera->cin_ResolvedSerial = notice.Serial;
		}

		ReleaseSemaphore( &camera->cin_Gate );

		FreeVec( request.cm_Data );
	}

	if ( ( camera->cin_PendingNoticeCount ) && ( skipped_change ) )
	{
		ObtainSemaphore( &camera->cin_Gate );

		// If the budget expired before resolving a successor, use a validated scan.
		if ( skipped_change > camera->cin_RescanSerial )
		{
			camera->cin_RescanSerial = skipped_change;
		}

		ReleaseSemaphore( &camera->cin_Gate );
	}
}

// --
