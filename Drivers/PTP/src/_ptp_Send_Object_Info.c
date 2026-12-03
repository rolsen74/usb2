
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

S32
_ptp_Send_Object_Info( struct FS_ObjNode *node, U16 format, U64 size, U32 use_properties )
{
	struct CommandMessage request;
	struct FS_ObjNode *parent;

	U8 info[52 + 1 + 2 * 255 + 3];
	U32 index;
	U32 name_offset;
	U32 handle;
	S32 error;

	parent = node->on_Parent_dir;

	memset( info, 0, sizeof( info ) );

	memset( &request, 0, sizeof( request ) );

	request.cm_Parameters[0] = node->on_Storage;
	request.cm_Parameters[1] = parent->on_Handle ? parent->on_Handle : 0xffffffffU;
	request.cm_SendData = TRUE;
	request.cm_NoObjectData = format == PTP_Format_Association;
	request.cm_Data = info;

	if ( use_properties )
	{
		request.cm_Operation = PTP_MTP_SendObjectPropList;
		request.cm_ParameterCount = 5;
		request.cm_Parameters[2] = format;
		request.cm_Parameters[3] = size >> 32;
		request.cm_Parameters[4] = size;

		// One String property, ObjectFileName. The new object's handle is zero.
		info[0] = 1;
		info[8] = (U8) PTP_MTP_ObjectFileName;
		info[9] = PTP_MTP_ObjectFileName >> 8;
		info[10] = (U8) PTP_MTP_TypeString;
		info[11] = PTP_MTP_TypeString >> 8;
		name_offset = 12;
	}
	else
	{
		request.cm_Operation = PTP_Send_Object_Info;
		request.cm_ParameterCount = 2;
		info[4] = format;
		info[5] = format >> 8;
		if ( size > PTP_MAX_UPLOAD )
		{
			request.cm_Requires = PTP_CAP_ANDROID_LARGE_UPLOAD;
		}

		size = MIN( size, (U64) UINT32_MAX );
		info[8] = size;
		info[9] = size >> 8;
		info[10] = size >> 16;
		info[11] = size >> 24;

		if ( format == PTP_Format_Association )
		{
			info[42] = 1; // Generic folder.
		}

		name_offset = 52;
	}

	info[name_offset] = node->on_NameLen + 1;

	for ( index = 0; index < node->on_NameLen; index++ )
	{
		info[name_offset + 1 + 2 * index] = node->on_Name[index];
	}

	request.cm_Limit = name_offset + 1 + 2 * ( node->on_NameLen + 1 ) + ( use_properties ? 0 : 3 );

	error = _fs_Camera_Request_Node( parent, &request );

	if ( error )
	{
		return ( error );
	}

	handle = request.cm_Reply[2];

	if ( ( request.cm_ReplyCount < 3 ) || ( request.cm_Reply[0] != node->on_Storage ) ||
		( ( request.cm_Reply[1] != parent->on_Handle ) && ( parent->on_Handle || request.cm_Reply[1] != 0xffffffffU ) ) ||
		( ! handle ) || ( handle == 0xffffffffU ) )
	{
		parent->on_ReconcilePending = TRUE;

		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	node->on_Handle = handle;
	node->on_Format = format;
	node->on_ObjectSerial = request.cm_ObjectSerial;

	return ( 0 );
}

// --
