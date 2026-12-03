
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static void
DiscardNotices( struct CameraInfoNode *camera )
{
	camera->cin_RescanSerial = ++camera->cin_NoticeSerial;
	camera->cin_ResolvedSerial = camera->cin_RescanSerial;
	camera->cin_PendingNoticeCount = 0;
	camera->cin_ObjectNoticeCount = 0;
	camera->cin_ResolvingNotice.Serial = 0;
	camera->cin_LostRemovalCount = 0;
	camera->cin_LostRemovalSerial = 0;
}

// --

static void
QueueObject( struct CameraInfoNode *camera, U32 handle, enum PTPObjectNoticeKind kind )
{
	struct PTPObjectNotice *notice;

	U32 idx;

	if ( ( ! handle ) || ( handle == 0xffffffffU ) )
	{
		return;
	}

	ObtainSemaphore( &camera->cin_Gate );

	for ( idx = camera->cin_PendingNoticeCount; idx; idx-- )
	{
		notice = &camera->cin_PendingNotices[idx - 1];

		if ( notice->Handle == handle )
		{
			if ( ( notice->Kind == kind ) && ( kind != PTP_NOTICE_CHANGED ) )
			{
				ReleaseSemaphore( &camera->cin_Gate );

				return;
			}

			break;
		}
	}

	if ( camera->cin_PendingNoticeCount == PTP_MAX_OBJECT_NOTICES )
	{
		notice = &camera->cin_PendingNotices[0];
		_usb_Forget_Notice( camera, notice );

		camera->cin_ResolvedSerial = notice->Serial;

		camera->cin_PendingNoticeCount--;

		memmove( camera->cin_PendingNotices, camera->cin_PendingNotices + 1,
			camera->cin_PendingNoticeCount * sizeof( *notice ) );
	}

	notice = &camera->cin_PendingNotices[camera->cin_PendingNoticeCount++];
	notice->Serial = ++camera->cin_NoticeSerial;
	notice->Handle = handle;
	notice->Kind = kind;
	notice->Storage = 0;
	notice->Parent = 0;
	notice->Format = 0;

	if ( kind == PTP_NOTICE_CHANGED )
	{
		_fs_Object_MarkChanged( camera, notice );
	}

	ReleaseSemaphore( &camera->cin_Gate );
}

// --

S32
_usb_Read_Events( struct USB_Struct *us, struct USB2_IORequest *io )
{
	struct CameraInfoNode *camera;

	const U8 *data;
	U32 remaining;
	U32 length;
	U32 count;
	U32 storage;
	U16 type;
	U16 code;

	camera = & us->us_CameraNode;
	data = io->io_Data;
	remaining = io->io_Actual;

	if ( io->io_Error == USB2Err_Device_Detached )
	{
		us->us_Detached = TRUE;
	}

	if ( ( io->io_Error ) || ( remaining > io->io_Length ) )
	{
		MYINFO( "PTP-USB : Event read failed (%ld)", (S32) io->io_Error );

		return ( FALSE );
	}

	while( remaining )
	{
		if ( us->us_EventUsed < sizeof( length ) )
		{
			count = MIN( remaining, sizeof( length ) - us->us_EventUsed );

			memcpy( us->us_EventData + us->us_EventUsed, data, count );

			us->us_EventUsed += count;
			data += count;
			remaining -= count;

			if ( us->us_EventUsed < sizeof( length ) )
			{
				break;
			}
		}

		memcpy( & length, us->us_EventData, sizeof( length ) );

		length = LE_SWAP32( length );

		if ( ( length < 12 ) || ( length > sizeof( us->us_EventData ) ) || ( length & 3 ) )
		{
			us->us_EventUsed = 0;

			_usb_Invalidate_Storage( us, FALSE );

			break;
		}

		count = MIN( remaining, length - us->us_EventUsed );

		memcpy( us->us_EventData + us->us_EventUsed, data, count );

		us->us_EventUsed += count;
		data += count;
		remaining -= count;

		if ( us->us_EventUsed == length )
		{
			type = us->us_EventData[4] | ( (U16) us->us_EventData[5] << 8 );
			code = us->us_EventData[6] | ( (U16) us->us_EventData[7] << 8 );
			us->us_EventUsed = 0;

			if ( ( type == CTYPE_Event ) && ( length == 16 ) &&
				( ( code == PTP_Event_ObjectAdded ) || ( code == PTP_Event_ObjectRemoved ) || ( code == PTP_Event_ObjectInfoChanged ) ) )
			{
				memcpy( &storage, us->us_EventData + 12, sizeof( storage ) );

				QueueObject( camera, LE_SWAP32( storage ), code == PTP_Event_ObjectAdded ? PTP_NOTICE_ADDED :
					( code == PTP_Event_ObjectRemoved ? PTP_NOTICE_REMOVED : PTP_NOTICE_CHANGED ) );
			}
			else if ( ( type == CTYPE_Event ) && ( ( code == PTP_Event_DeviceReset ) ||
				( code == PTP_Event_UnreportedStatus ) ) )
			{
				us->us_RefreshDeviceInfo = TRUE;

				if ( code == PTP_Event_DeviceReset )
				{
					us->us_SessionLost = TRUE;
					us->us_TransportFailed = TRUE;
				}

				_usb_Invalidate_Storage( us, FALSE );
			}
			else if ( ( type == CTYPE_Event ) && ( code == PTP_Event_DeviceInfoChanged ) )
			{
				us->us_RefreshDeviceInfo = TRUE;
			}
			else if ( ( type == CTYPE_Event ) && ( length >= 16 ) && ( code == PTP_Event_StorageInfoChanged ) )
			{
				__atomic_add_fetch( &camera->cin_StorageInfoSerial, 1, __ATOMIC_RELAXED );
			}
			else if ( ( type == CTYPE_Event ) && ( length >= 20 ) && ( code == PTP_Event_ObjectPropChanged ) )
			{
				memcpy( &storage, us->us_EventData + 12, sizeof( storage ) );

				QueueObject( camera, LE_SWAP32( storage ), PTP_NOTICE_CHANGED );
			}
			else if ( ( type == CTYPE_Event ) && ( length >= 16 ) &&
				( ( code == PTP_Event_StoreAdded ) || ( code == PTP_Event_StoreRemoved ) ) )
			{
				memcpy( &storage, us->us_EventData + 12, sizeof( storage ) );

				storage = LE_SWAP32( storage );

				ObtainSemaphore( &camera->cin_Gate );

				camera->cin_StorageGeneration++;


				if ( code == PTP_Event_StoreRemoved )
				{
					if ( camera->cin_RemovalCount == PTP_MAX_REMOVALS )
					{
						camera->cin_InvalidateStores = TRUE;
						camera->cin_RemovalCount = 0;
					}
					else
					{
						camera->cin_Removals[camera->cin_RemovalCount++] = storage;
					}
				}

				ReleaseSemaphore( &camera->cin_Gate );
			}
		}
	}

	return ( TRUE );
}

// --

void
_usb_Invalidate_Storage( struct USB_Struct *us, S32 event_loss )
{
	struct CameraInfoNode *camera;

	camera = &us->us_CameraNode;

	ObtainSemaphore( &camera->cin_Gate );

	camera->cin_StorageGeneration++;
	camera->cin_InvalidateStores = TRUE;
	camera->cin_RemovalCount = 0;

	DiscardNotices( camera );

	if ( event_loss )
	{
		camera->cin_EventsReliable = FALSE;
	}

	ReleaseSemaphore( &camera->cin_Gate );
}

// --
