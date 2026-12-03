
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U16
ObjectFormat( STR name )
{
	static const struct
	{
		STR Extension;
		U16 Format;
	} formats[] =
	{
		{ "jpg", 0x3801 }, { "jpeg", 0x3801 }, { "tif", 0x380d },
		{ "tiff", 0x380d }, { "bmp", 0x3804 }, { "gif", 0x3807 },
		{ "png", 0x380b }, { "txt", 0x3004 }, { "wav", 0x3008 },
		{ "mp3", 0x3009 }, { "avi", 0x300a }, { "mpg", 0x300b },
		{ "mpeg", 0x300b },
	};

	STR extension;
	U32 length;
	U32 index;

	extension = strrchr( name, '.' );

	if ( extension )
	{
		extension++;

		length = strlen( extension );

		for( index = 0; index < sizeof( formats ) / sizeof( formats[0] ); index++ )
		{
			if ( ( strlen( formats[index].Extension ) == length ) &&
				( ! Strnicmp( extension, formats[index].Extension, length ) ) )
			{
				return ( formats[index].Format );
			}
		}
	}

	return ( 0x3000 );
}

// --

S32
_fs_File_Upload( struct FS_Struct *fs, struct FS_ObjLock *lock )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode *node;
	struct CommandMessage request;

	U64 size;
	U32 capabilities;
	U32 index;
	U16 fallback;
	U16 format;
	S32 error;
	S32 closed;
	S32 properties;

	if ( lock->WriteError )
	{
		return ( lock->WriteError );
	}

	node = lock->Node;

	if ( ! _fs_Node_Online( node ) )
	{
		return ( ERROR_DEVICE_NOT_MOUNTED );
	}

	error = _fs_Storage_Load( fs, node->on_CameraRoot );

	if ( ! error )
	{
		error = _fs_Object_Refresh( fs, node );
	}

	if ( error )
	{
		return ( error );
	}

	error = _fs_Storage_CheckWrite( node );

	if ( error )
	{
		return ( error );
	}

	closed = Close( lock->Cache );

	lock->Cache = 0;

	if ( ! closed )
	{
		error = IoErr();

		return ( error ? error : ERROR_DISK_FULL );
	}

	lock->Cache = Open( lock->CacheName, MODE_OLDFILE );

	if ( ! lock->Cache )
	{
		error = IoErr();

		return ( error ? error : ERROR_OBJECT_NOT_FOUND );
	}

	size = node->on_File_Size;

	format = ObjectFormat( node->on_Name );

	camera = node->on_CameraRoot->on_Camera;

	ObtainSemaphore( &camera->cin_Gate );

	fallback = 0;

	for ( index = 0; index < camera->cin_FormatCount; index++ )
	{
		if ( camera->cin_Formats[index] == format )
		{
			break;
		}

		if ( camera->cin_Formats[index] == 0x3000 )
		{
			fallback = 0x3000;
		}
	}

	if ( ( camera->cin_FormatCount ) && ( index == camera->cin_FormatCount ) )
	{
		format = fallback;
	}

	ReleaseSemaphore( &camera->cin_Gate );

	if ( ! format )
	{
		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	capabilities = __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED );
	properties = ( ( size > PTP_MAX_UPLOAD ) || ( ! ( capabilities & PTP_CAP_SEND_INFO ) ) ) &&
		( capabilities & PTP_CAP_SEND_PROP_LIST );

	if ( ( size > PTP_MAX_UPLOAD ) && ( ! properties ) )
	{
		if ( ! ( capabilities & PTP_CAP_ANDROID_LARGE_UPLOAD ) )
		{
			return ( ERROR_OBJECT_TOO_LARGE );
		}

		if ( ! node->on_StorageRoot->on_StorageSpace.Capacity )
		{
			return ( ERROR_ACTION_NOT_KNOWN );
		}

		if ( size > node->on_StorageRoot->on_StorageSpace.Free )
		{
			return ( ERROR_DISK_FULL );
		}
	}

	if ( ( properties ) && ( node->on_StorageRoot->on_StorageSpace.Capacity ) &&
		( size > node->on_StorageRoot->on_StorageSpace.Free ) )
	{
		return ( ERROR_DISK_FULL );
	}

	error = _ptp_Send_Object_Info( node, format, size, properties );

	if ( error )
	{
		return ( error );
	}

	memset( & request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Send_Object;
	request.cm_SendData = TRUE;
	request.cm_Input = lock->Cache;
	request.cm_Limit = size;

	error = _fs_Camera_Request_Node( node, &request );

	if ( ! error )
	{
		camera = node->on_CameraRoot->on_Camera;

		ObtainSemaphore( &camera->cin_Gate );

		if ( ( ! camera->cin_Online ) || ( request.cm_Generation != camera->cin_StorageGeneration ) ||
			( node->on_ObjectSerial < camera->cin_LostRemovalSerial ) ||
			( ! _fs_Object_Current( camera, node, TRUE ) ) )
		{
			error = ERROR_DEVICE_NOT_MOUNTED;
		}
		else
		{
			node->on_Pending = FALSE;

			// A creation notification may have arrived before this node entered the index.
			if ( ( node->on_ObjectSerial < camera->cin_RescanSerial ) || ( ! _fs_Object_Current( camera, node, TRUE ) ) )
			{
				node->on_ChangeSerial = camera->cin_NoticeSerial;
			}

			_fs_Object_Track( camera, node );
		}

		ReleaseSemaphore( &camera->cin_Gate );

		if ( ! error )
		{
			DateStamp( & node->on_Parent_dir->on_Date );
		}
	}

	return ( error );
}

// --
