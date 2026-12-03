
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
AndroidExtension( const U8 *data, U32 count )
{
	static const char extension[] = "android.com: 1.0";

	U32 start;
	U32 end;
	U32 index;

	if ( ( ! count ) || ( data[2 * ( count - 1 )] ) || ( data[2 * ( count - 1 ) + 1] ) )
	{
		return ( FALSE );
	}

	count--;
	start = 0;

	while ( start < count )
	{
		while ( ( start < count ) && ( data[2 * start] == ' ' ) && ( ! data[2 * start + 1] ) )
		{
			start++;
		}

		end = start;

		while ( ( end < count ) && ( ( data[2 * end] != ';' ) || ( data[2 * end + 1] ) ) )
		{
			end++;
		}

		if ( end - start == sizeof( extension ) - 1 )
		{
			for ( index = 0; index < sizeof( extension ) - 1; index++ )
			{
				if ( ( data[2 * ( start + index )] != extension[index] ) || ( data[2 * ( start + index ) + 1] ) )
				{
					break;
				}
			}

			if ( index == sizeof( extension ) - 1 )
			{
				return ( TRUE );
			}
		}

		start = end + 1;
	}

	return ( FALSE );
}

// --

S32
_usb_Query_Device_Info( struct USB_Struct *us )
{
	struct CommandMessage request;

	const U8 *data;
	char *name;
	U32 remaining;
	U32 field;
	U32 count;
	U32 bytes;
	U32 index;
	U32 capabilities;
	U32 format_count;
	U16 formats[PTP_MAX_FORMATS];
	U16 code;
	S32 info;
	S32 send;
	S32 storage_info;
	S32 store_added;
	S32 store_removed;
	S32 object_added;
	S32 object_removed;
	S32 valid;
	S32 mtp;
	S32 android;
	U32 extension;

	memset( & request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Get_Device_Info;
	request.cm_Allocate = TRUE;
	request.cm_WantData = TRUE;
	request.cm_Limit = PTP_METADATA_LIMIT;

	_usb_Transaction( us, & request );

	data = request.cm_Data;
	remaining = request.cm_Actual;
	name = us->us_CameraNode.cin_Name;
	capabilities = 0;
	info = FALSE;
	send = FALSE;
	storage_info = FALSE;
	store_added = FALSE;
	store_removed = FALSE;
	object_added = FALSE;
	object_removed = FALSE;
	valid = FALSE;
	format_count = 0;

	if ( ( request.cm_Error ) || ( remaining < 11 ) )
	{
		goto done;
	}

	// Skip the fixed header, vendor extension string and FunctionalMode.
	bytes = 11 + 2 * data[8];

	if ( bytes > remaining )
	{
		goto done;
	}

	memcpy( &extension, data + 2, sizeof( extension ) );

	extension = LE_SWAP32( extension );
	mtp = ( extension == 6 ) || ( extension == UINT32_MAX );

	android = mtp && AndroidExtension( data + 9, data[8] );

	data += bytes;
	remaining -= bytes;

	// Operations, events, properties, capture formats and image formats.
	for( field = 0; field < 5; field++ )
	{
		if ( remaining < sizeof( count ) )
		{
			goto done;
		}

		memcpy( & count, data, sizeof( count ) );

		count = LE_SWAP32( count );
		data += sizeof( count );
		remaining -= sizeof( count );

		if ( count > remaining / 2 )
		{
			goto done;
		}

		if ( field <= 1 )
		{
			for( index = 0; index < count * 2; index += 2 )
			{
				code = data[index] | ( (U16) data[index + 1] << 8 );
				if ( ! field )
				{
					info |= code == PTP_Send_Object_Info;
					send |= code == PTP_Send_Object;
					storage_info |= code == PTP_Get_Storage_Info;

					switch ( code )
					{
						case PTP_Get_Partial_Object: capabilities |= PTP_CAP_PARTIAL; break;
						case PTP_MTP_GetPartialObject64: capabilities |= PTP_CAP_PARTIAL64; break;
						case PTP_MTP_GetObjectPropsSupported: capabilities |= PTP_CAP_GET_PROPS_SUPPORTED; break;
						case PTP_MTP_GetObjectPropDesc: capabilities |= PTP_CAP_GET_PROP_DESC; break;
						case PTP_MTP_GetObjectPropValue: capabilities |= PTP_CAP_GET_PROP; break;
						case PTP_MTP_GetObjectPropList: capabilities |= PTP_CAP_GET_PROP_LIST; break;
						case PTP_MTP_SetObjectPropValue: capabilities |= PTP_CAP_SET_PROP; break;
						case PTP_MTP_SendObjectPropList: capabilities |= PTP_CAP_SEND_PROP_LIST; break;
						case PTP_Delete_Object: capabilities |= PTP_CAP_DELETE; break;
						case PTP_Move_Object: capabilities |= PTP_CAP_MOVE; break;
						case PTP_Initiate_Capture: capabilities |= PTP_CAP_CAPTURE; break;
						case PTP_Get_Thumb: capabilities |= PTP_CAP_THUMBNAIL; break;
						case PTP_Get_DevicePropDesc: capabilities |= PTP_CAP_DESCRIBE_DEVICE_PROP; break;
						case PTP_Get_DevicePropValue: capabilities |= PTP_CAP_GET_DEVICE_PROP; break;
						case PTP_Set_DevicePropValue: capabilities |= PTP_CAP_SET_DEVICE_PROP; break;
					}
				}
				else
				{
					store_added |= code == PTP_Event_StoreAdded;
					store_removed |= code == PTP_Event_StoreRemoved;
					object_added |= code == PTP_Event_ObjectAdded;
					object_removed |= code == PTP_Event_ObjectRemoved;

					if ( ( code == PTP_Event_ObjectInfoChanged ) || ( code == PTP_Event_ObjectPropChanged ) )
					{
						capabilities |= PTP_CAP_OBJECT_CHANGE;
					}
				}
			}
		}
		else if ( ( field == 4 ) && ( count <= PTP_MAX_FORMATS ) )
		{
			format_count = count;

			for ( index = 0; index < count; index++ )
			{
				formats[index] = data[index * 2] | ( (U16) data[index * 2 + 1] << 8 );
			}
		}

		data += count * 2;
		remaining -= count * 2;
	}

	ObtainSemaphore( &us->us_CameraNode.cin_Gate );

	capabilities |= info ? PTP_CAP_SEND_INFO : 0;

	if ( android )
	{
		capabilities |= PTP_CAP_ANDROID;

		if ( ( send ) && ( info ) && ( storage_info ) )
		{
			capabilities |= PTP_CAP_ANDROID_LARGE_UPLOAD;
		}
	}

	if ( ! send )
	{
		capabilities &= ~PTP_CAP_SEND_PROP_LIST;
	}

	__atomic_store_n( &us->us_CameraNode.cin_Capabilities, capabilities, __ATOMIC_RELAXED );

	__atomic_store_n( &us->us_CameraNode.cin_CanUpload, send && ( info || ( capabilities & PTP_CAP_SEND_PROP_LIST ) ), __ATOMIC_RELAXED );
	__atomic_store_n( &us->us_CameraNode.cin_CanReadStorageInfo, storage_info, __ATOMIC_RELAXED );
	us->us_CameraNode.cin_StorageEvents = store_added && store_removed;
	us->us_CameraNode.cin_ObjectEvents = object_added && object_removed;
	if ( mtp )
	{
		__atomic_store_n( &us->us_CameraNode.cin_MTP, TRUE, __ATOMIC_RELAXED );
	}
	us->us_CameraNode.cin_FormatCount = format_count;

	memcpy( us->us_CameraNode.cin_Formats, formats, format_count * sizeof( formats[0] ) );

	valid = TRUE;

	ReleaseSemaphore( &us->us_CameraNode.cin_Gate );

	if ( ( ! remaining ) || ( us->us_Published ) )
	{
		goto done;
	}

	// Skip Manufacturer. The following PTP string is Model.
	bytes = 1 + 2 * data[0];

	if ( bytes >= remaining )
	{
		goto done;
	}

	data += bytes;
	remaining -= bytes;

	_ptp_Read_Name( data, remaining, name, sizeof( us->us_CameraNode.cin_Name ) );

done:

	FreeVec( request.cm_Data );

	return ( valid );
}

// --
